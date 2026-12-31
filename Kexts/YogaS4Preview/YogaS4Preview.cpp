#include <Headers/kern_api.hpp>
#include <Headers/plugin_start.hpp>
#include <IOKit/IOMemoryDescriptor.h>
#include <mach/vm_region.h>
#include <sys/proc.h>

namespace {
// 82CY, 24H350. The two SkyLight callbacks pass only addresses and lengths.
constexpr unsigned width = 2560, height = 1600, stride = width * 4;
constexpr unsigned imageSize = height * stride;
constexpr unsigned composite = VM_MEMORY_APPLICATION_SPECIFIC_1;
constexpr unsigned hardware = composite + 1;
constexpr unsigned bgraTag = 0x42475241, readbackTag = 0x48575242;

unsigned (*userFrames)(uintptr_t *, unsigned, const void *, void *);
kern_return_t (*allocate)(vm_map_t, mach_vm_address_t *, mach_vm_size_t, int);
vm_map_t (*currentMap)();
kern_return_t (*region)(vm_map_t, mach_vm_address_t *, mach_vm_size_t *, unsigned *,
                        vm_region_recurse_info_t, mach_msg_type_number_t *);

bool windowServer() {
    char name[32];
    proc_selfname(name, sizeof(name));
    return !strcmp(name, "WindowServer");
}

// The syscall stub has no frame. The next saved PC is the caller of
// mach_vm_allocate. Both PCs share the same dyld cache slide.
unsigned source() {
    uintptr_t pc[2];
    if (userFrames(pc, 2, nullptr, nullptr) != 2) return 0;
    constexpr uintptr_t trap = 0x7ff801e929a6;
    if (pc[0] < trap || pc[0] >= 0x800000000000 || ((pc[0] - trap) & 4095)) return 0;
    const auto caller = pc[1] - (pc[0] - trap);
    if (caller == 0x7ff807d86d95) return hardware;
    if (caller != 0x7ff807d86eca) return 0;
    // device_composite_windows must still request WSPixelFormat 4 (BGRA).
    const uint8_t bgra[] = {0xb9, 4, 0, 0, 0, 0x41, 0xb8, 1, 0, 0, 0};
    uint8_t code[sizeof(bgra)];
    return !copyin(pc[1] + 0xe4, code, sizeof(code)) && !memcmp(code, bgra, sizeof(code)) ? composite : 0;
}

kern_return_t allocateImage(vm_map_t map, mach_vm_address_t *address, mach_vm_size_t size, int flags) {
    if (size == imageSize && flags == VM_FLAGS_ANYWHERE && windowServer())
        flags |= source() << 24;
    return allocate(map, address, size, flags);
}

// Only the descriptor creation in extAcknowledgeNotificationImpl. Transfer
// provenance while the WindowServer mapping still exists, not at sleep time.
IOMemoryDescriptor *describe(mach_vm_address_t address, mach_vm_size_t size, IOOptionBits options, task_t task) {
    auto md = IOMemoryDescriptor::withAddressRange(address, size, options, task);
    if (!md || size != imageSize || !windowServer()) return md;
    vm_region_submap_info_data_64_t info {};
    mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
    unsigned depth = 0;
    auto start = address;
    mach_vm_size_t length = 0;
    if (region(currentMap(), &start, &length, &depth, reinterpret_cast<int *>(&info), &count) == KERN_SUCCESS &&
        !info.is_submap && start <= address && address - start <= length && size <= length - (address - start)) {
        if (info.user_tag == composite) md->setTag(bgraTag);
        if (info.user_tag == hardware) md->setTag(readbackTag);
    }
    return md;
}

// IOGraphicsFamily 599 specializes CompressData for two slots and three gamma
// channels; neither constant is an argument in the installed machine code.
using Compress = int (*)(uint8_t **, unsigned, unsigned, unsigned, unsigned, unsigned,
                         uint8_t *, unsigned, unsigned, unsigned, uint8_t *);
Compress compress;
int save(uint8_t **bits, unsigned bytes, unsigned depth, unsigned w, unsigned h, unsigned row,
         uint8_t *out, unsigned capacity, unsigned gammaCount, unsigned gammaWidth, uint8_t *gamma) {
    const auto original = depth;
    char slots[] = "--";
    if (bytes == 4 && w == width && h == height && row == stride && bits[0]) {
        // saveFramebuffer keeps map[2] at rbp-0x60 and bits[2] at rbp-0x40.
        auto maps = reinterpret_cast<IOMemoryMap **>(reinterpret_cast<uintptr_t>(bits) - 0x20);
        for (unsigned i = 0; i < 2; ++i) {
            if (!bits[i]) continue;
            auto md = maps[i] ? maps[i]->getMemoryDescriptor() : nullptr;
            auto tag = md ? md->getTag() : 0;
            slots[i] = tag == bgraTag ? 'B' : tag == readbackTag ? 'H' : '?';
        }
        // Both images share one header. An absent lock image is zero-filled.
        if (depth == 30 && slots[0] == 'B' && (slots[1] == '-' || slots[1] == 'B')) depth = 32;
    }
    int length = compress(bits, bytes, depth, w, h, row, out, capacity, gammaCount, gammaWidth, gamma);
    char result[80];
    snprintf(result, sizeof(result), "slots=%s input=%u header=%u length=%d", slots, original,
             length >= 16 ? reinterpret_cast<uint32_t *>(out)[3] : 0, length);
    IORegistryEntry::getRegistryRoot()->setProperty("YogaS4Preview-last", result);
    return length;
}

const char *paths[] = {"/System/Library/Extensions/IOGraphicsFamily.kext/Contents/MacOS/IOGraphicsFamily"};
KernelPatcher::KextInfo graphics {"com.apple.iokit.IOGraphicsFamily", paths, 1, {true}};
void install(void *, KernelPatcher &p, size_t id, mach_vm_address_t base, size_t size) {
    if (id != graphics.loadIndex) return;
    auto report = [](const char *s) { IORegistryEntry::getRegistryRoot()->setProperty("YogaS4Preview-status", s); };
    auto symbol = [&p](const char *s) { return p.solveSymbol(KernelPatcher::KernelID, s); };
    auto trap = symbol("__kernelrpc_mach_vm_allocate_trap");
    allocate = reinterpret_cast<decltype(allocate)>(symbol("_mach_vm_allocate_external"));
    userFrames = reinterpret_cast<decltype(userFrames)>(symbol("_backtrace_user"));
    currentMap = reinterpret_cast<decltype(currentMap)>(symbol("_current_map"));
    region = reinterpret_cast<decltype(region)>(symbol("_mach_vm_region_recurse"));
    if (!trap || !allocate || !userFrames || !currentMap || !region) {
        p.clearError(); report("missing kernel symbol"); return;
    }
    const uint8_t uuid[] = {0xca,0x8b,0x49,0xbc,0x36,0x55,0x31,0x2c,0x91,0xaa,0xfb,0x84,0x82,0x51,0xc7,0x8e};
    const uint8_t allocCall[] = {0x8b,0x4b,0x18,0x48,0x8d,0x75,0xe8,0xe8,0xb0,0x4e,0x12,0};
    const uint8_t mdCall[] = {0xba,2,0,1,0,0x48,0x89,0xc1,0xe8,0x60,0x41,4,0xeb};
    const uint8_t mapLocal[] = {0x48,0x8d,0x45,0xa0,0x48,0x89,0x45,0xb0};
    const uint8_t saveCall[] = {0x48,0x8d,0x7d,0xc0,0x45,0x89,0xe1,0x41,0x52,0x41,0x56,0x41,0x53,
                                0x41,0x57,0xff,0xb0,0x60,2,0,0,0xe8,0x1b,1,0,0};
    if (size < 0x1a338 || memcmp(reinterpret_cast<void *>(base+0x5c0), uuid, sizeof(uuid)) ||
        memcmp(reinterpret_cast<void *>(base+0x1a31f), mdCall, sizeof(mdCall)) ||
        memcmp(reinterpret_cast<void *>(base+0x16794), mapLocal, sizeof(mapLocal)) ||
        memcmp(reinterpret_cast<void *>(base+0x16960), saveCall, sizeof(saveCall)) ||
        memcmp(reinterpret_cast<void *>(trap+0x54), allocCall, sizeof(allocCall)) ||
        reinterpret_cast<uintptr_t>(allocate) != trap + 0x124f10) {
        report("layout mismatch"); return;
    }
    compress = reinterpret_cast<Compress>(base + 0x16a95);
    struct Call { uintptr_t site, target; } calls[] = {
        {base + 0x1a327, reinterpret_cast<uintptr_t>(describe)},
        {base + 0x16975, reinterpret_cast<uintptr_t>(save)},
        {trap + 0x5b, reinterpret_cast<uintptr_t>(allocateImage)}
    };
    for (auto c : calls) {
        auto delta = intptr_t(c.target) - intptr_t(c.site + 5);
        if (delta != int32_t(delta)) { report("call out of range"); return; }
    }
    if (MachInfo::setKernelWriting(true, KernelPatcher::kernelWriteLock) != KERN_SUCCESS) {
        report("write denied"); return;
    }
    for (auto c : calls) {
        auto delta = int32_t(c.target - (c.site + 5));
        memcpy(reinterpret_cast<void *>(c.site + 1), &delta, 4);
    }
    MachInfo::setKernelWriting(false, KernelPatcher::kernelWriteLock);
    for (auto c : calls) {
        int32_t delta;
        memcpy(&delta, reinterpret_cast<const void *>(c.site + 1), 4);
        if (intptr_t(c.site + 5) + delta != intptr_t(c.target)) { report("readback failed"); return; }
    }
    report("installed");
}
const char *off[] = {"-yogas4previewoff"};
}

PluginConfiguration ADDPR(config) {
    "YogaS4Preview", parseModuleVersion(xStringify(MODULE_VERSION)), LiluAPI::AllowNormal,
    off, arrsize(off), nullptr, 0, nullptr, 0, KernelVersion::Sequoia, KernelVersion::Sequoia,
    [] { lilu.onKextLoad(&graphics, 1, install); }
};
extern "C" {
extern kmod_start_func_t ADDPR(kern_start), _start;
extern kmod_stop_func_t ADDPR(kern_stop), _stop;
KMOD_EXPLICIT_DECL(org.nostalfinals.YogaS4Preview, "1.0.0", _start, _stop)
kmod_start_func_t *_realmain = ADDPR(kern_start);
kmod_stop_func_t *_antimain = ADDPR(kern_stop);
int _kext_apple_cc = __APPLE_CC__;
}
