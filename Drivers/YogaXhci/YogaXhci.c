#include <Uefi.h>
#include <Protocol/PciIo.h>

// Lenovo 82CY: 03:00.3 and 03:00.4, each with a 1 MiB BAR0.
static EFI_PCI_IO_PROTOCOL *controllers[2];
static EFI_GUID pciGuid = EFI_PCI_IO_PROTOCOL_GUID;

static BOOLEAN read32(EFI_PCI_IO_PROTOCOL *pci, UINT32 offset, UINT32 *value) {
    return !EFI_ERROR(pci->Mem.Read(pci, EfiPciIoWidthUint32, 0, offset, 1, value)) && *value != MAX_UINT32;
}

static BOOLEAN claim(EFI_PCI_IO_PROTOCOL *pci) {
    UINT32 value;
    if (!read32(pci, 0x10, &value)) return FALSE;
    UINT32 offset = (value >> 16) * 4;
    for (unsigned i = 0; i < 64 && offset >= 0x20 && offset <= 0xffff8; ++i) {
        if (!read32(pci, offset, &value)) return FALSE;
        if ((value & 0xff) != 1) {
            UINT32 next = (value >> 8) & 0xff;
            if (!next) break;
            offset += next * 4;
            continue;
        }
        // USBLEGSUP: write only the OS semaphore, never force BIOS release.
        if (!(value & BIT24)) {
            UINT8 osOwned = 1;
            if (EFI_ERROR(pci->Mem.Write(pci, EfiPciIoWidthUint8, 0, offset + 3, 1, &osOwned))) return FALSE;
        }
        // No boot-service timers or allocations during ExitBootServices.
        // About 1 s on the 5600U (2.296 GHz invariant TSC); allow an SMI to finish.
        UINT64 start = __builtin_ia32_rdtsc();
        do {
            if (!read32(pci, offset, &value)) return FALSE;
            if ((value & (BIT16 | BIT24)) == BIT24) return TRUE;
            __asm__ volatile("pause");
        } while (__builtin_ia32_rdtsc() - start < 2300000000ULL);
        return FALSE;
    }
    return TRUE;
}

static VOID EFIAPI handoff(EFI_EVENT event, VOID *context) {
    (void)event;
    (void)context;
    if (claim(controllers[0])) claim(controllers[1]);
}

// Keep one base relocation for firmware PE loaders that require it.
static EFI_EVENT_NOTIFY volatile notify = handoff;

EFI_STATUS EFIAPI UefiMain(EFI_HANDLE image, EFI_SYSTEM_TABLE *st) {
    (void)image;
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_HANDLE *handles;
    UINTN count;
    EFI_STATUS status = bs->LocateHandleBuffer(ByProtocol, &pciGuid, NULL, &count, &handles);
    if (EFI_ERROR(status)) return status;
    for (UINTN i = 0; i < count; ++i) {
        EFI_PCI_IO_PROTOCOL *pci;
        UINTN seg, bus, dev, fn;
        UINT32 id, sub;
        if (EFI_ERROR(bs->HandleProtocol(handles[i], &pciGuid, (VOID **)&pci))) continue;
        if (EFI_ERROR(pci->GetLocation(pci, &seg, &bus, &dev, &fn))) continue;
        if (seg || bus != 3 || dev || (fn != 3 && fn != 4)) continue;
        if (EFI_ERROR(pci->Pci.Read(pci, EfiPciIoWidthUint32, 0, 1, &id)) || id != 0x16391022) continue;
        if (EFI_ERROR(pci->Pci.Read(pci, EfiPciIoWidthUint32, 0x2c, 1, &sub)) || sub != 0x382617aa) continue;
        controllers[fn - 3] = pci;
    }
    bs->FreePool(handles);
    if (!controllers[0] || !controllers[1]) return EFI_UNSUPPORTED;
    EFI_EVENT event;
    return bs->CreateEvent(EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_CALLBACK, notify, NULL, &event);
}
