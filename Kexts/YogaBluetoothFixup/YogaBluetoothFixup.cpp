#include <Headers/kern_api.hpp>
#include <Headers/plugin_start.hpp>
#include <kern/clock.h>
#include <sys/proc.h>

namespace {
const uint64_t *lastWake;
OSIterator *(*originalQuery)(OSDictionary *);

bool addNumber(OSDictionary *properties, const char *key, unsigned value) {
    auto number = OSNumber::withNumber(value, 32);
    if (!number) return false;
    bool ok = properties->setObject(key, number);
    number->release();
    return ok;
}

bool waitFor(const char *type, OSDictionary *properties, uint64_t deadline) {
    auto match = IOService::serviceMatching(type);
    if (!match) return false;
    IOService *service = nullptr;
    const uint64_t now = mach_absolute_time();
    if (now < deadline && match->setObject(gIOPropertyMatchKey, properties))
        service = IOService::waitForMatchingService(match, deadline - now);
    match->release();
    if (!service) return false;
    service->release();
    return true;
}

// Wait for the device itself to finish matching (including firmware), then
// both USB interfaces. All three waits share the same absolute deadline.
bool waitForRadio(uint64_t deadline) {
    auto props = OSDictionary::withCapacity(3);
    if (!props) return false;
    bool ready = addNumber(props, "idVendor", 0x0bda) && addNumber(props, "idProduct", 0x4852)
              && waitFor("IOUSBHostDevice", props, deadline);
    for (unsigned i = 0; ready && i < 2; ++i)
        ready = addNumber(props, "bInterfaceNumber", i) && waitFor("IOUSBHostInterface", props, deadline);
    props->release();
    return ready;
}

// Sequoia's bluetoothd takes a one-time USB snapshot before choosing USB vs
// UART. Wait *before* getMatchingServices takes the IOKit notification lock.
OSIterator *query(OSDictionary *match) {
    const uint64_t wake = __atomic_load_n(lastWake, __ATOMIC_RELAXED);
    const uint64_t start = mach_absolute_time(); // x86_64: one tick per ns
    constexpr uint64_t window = 3 * NSEC_PER_SEC;
    if (!wake || start - wake >= window || !match) return originalQuery(match);
    auto provider = OSDynamicCast(OSString, match->getObject(gIOProviderClassKey));
    if (!provider || !provider->isEqualTo("IOUSBHostDevice")) return originalQuery(match);
    char name[32] = {};
    proc_selfname(name, sizeof(name));
    if (strcmp(name, "bluetoothd")) return originalQuery(match);

    bool ready = waitForRadio(wake + window);
    uint64_t elapsed = mach_absolute_time() - start;
    char result[112];
    snprintf(result, sizeof(result), "pid=%d wake=%llu query=+%llums wait=%lluus %s",
             proc_selfpid(), wake, (start - wake) / NSEC_PER_MSEC, elapsed / NSEC_PER_USEC,
             ready ? "ready" : "timeout");
    IOLog("YogaBluetoothFixup: %s\n", result);
    auto root = IORegistryEntry::getRegistryRoot();
    root->setProperty("YogaBT-lastQuery", result);
    if (elapsed >= NSEC_PER_MSEC || !ready) root->setProperty("YogaBT-lastWait", result);
    return originalQuery(match);
}

void install(void *, KernelPatcher &patcher) {
    auto root = IORegistryEntry::getRegistryRoot();
    lastWake = reinterpret_cast<const uint64_t *>(patcher.solveSymbol(KernelPatcher::KernelID, "_gIOLastWakeAbsTime"));
    patcher.clearError();
    if (!lastWake) {
        root->setProperty("YogaBT-status", "no wake clock");
        return;
    }
    // The Sequoia function prologue contains a RIP-relative load at +10.
    KernelPatcher::RouteRequest route {"__ZN9IOService19getMatchingServicesEP12OSDictionary", query, originalQuery};
    bool ok = patcher.routeMultipleShort(KernelPatcher::KernelID, &route, 1);
    patcher.clearError();
    root->setProperty("YogaBT-status", ok ? "installed" : "route failed");
}

const char *off[] = {"-yogabtoff"};
}

PluginConfiguration ADDPR(config) {
    "YogaBluetoothFixup", parseModuleVersion(xStringify(MODULE_VERSION)), LiluAPI::AllowNormal,
    off, arrsize(off), nullptr, 0, nullptr, 0, KernelVersion::Sequoia, KernelVersion::Sequoia,
    [] { lilu.onPatcherLoad(install); }
};

extern "C" {
extern kmod_start_func_t ADDPR(kern_start), _start;
extern kmod_stop_func_t ADDPR(kern_stop), _stop;
KMOD_EXPLICIT_DECL(org.nostalfinals.YogaBluetoothFixup, "1.0.0", _start, _stop)
kmod_start_func_t *_realmain = ADDPR(kern_start);
kmod_stop_func_t *_antimain = ADDPR(kern_stop);
int _kext_apple_cc = __APPLE_CC__;
}
