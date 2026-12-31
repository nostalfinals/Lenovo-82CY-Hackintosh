#include <Uefi.h>
#include <IndustryStandard/PeImage.h>
#include <Protocol/LoadedImage.h>

static EFI_GUID loadedGuid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
static EFI_GUID appleGuid = {0x7c436110,0xab2a,0x4bbb,{0xa8,0x80,0xfe,0x41,0x99,0x5c,0x9f,0x82}};
static VOID *registration;
extern const UINT8 guardStart[], guardTableNext[], guardEnd[];

static BOOLEAN present(EFI_RUNTIME_SERVICES *rt, CHAR16 *name) {
    UINTN size = 0;
    return rt->GetVariable(name, &appleGuid, NULL, &size, NULL) == EFI_BUFFER_TOO_SMALL;
}

static BOOLEAN matches(const UINT8 *a, const VOID *bytes, UINTN size) {
    const UINT8 *b = bytes;
    for (UINTN i = 0; i < size; ++i) if (a[i] != b[i]) return FALSE;
    return TRUE;
}

// Match the complete calculation and the two destinations, not just JE.
// The status slot and registers used by guard.S are part of the signature.
static VOID patch(EFI_BOOT_SERVICES *bs, UINT8 *base, EFI_IMAGE_SECTION_HEADER *text,
                  EFI_IMAGE_SECTION_HEADER *data) {
    static const UINT8 finalize[] = {
        0x4c,0x8b,0x75,0xa0, 0x4c,0x89,0x74,0x24,0x28, 0x89,0x44,0x24,0x20,
        0x4c,0x89,0xc1, 0x45,0x31,0xc0, 0xe8
    };
    static const UINT8 load[] = {0x48,0x89,0x45,0xc0, 0x8b,0x05};
    static const UINT8 calculation[] = {
        0x44,0x29,0xf0, 0x4c,0x8b,0x75,0xa8, 0x41,0x89,0x86,0xa8,0,0,0,
        0x48,0x8b,0x8d,0xb0,0xfe,0xff,0xff, 0x89,0x59,4, 0x89,0xd8,
        0x48,0xc7,0x44,1,8,0,0,0x6f,0x68
    };
    static const UINT8 compare[] = {0x41,0x83,0xbe,0xa8,0,0,0,0, 0x74};
    static const UINT8 success[] = {0x48,0x8d,0x0d};
    static const UINT8 failure[] = {0xbb,0x72,0,0,0, 0x48,0x89,0xdf};
    static const CHAR8 label[] = "End FinalizeMemoryMap\0#[EB|H:WK]\n";
    const UINTN start = text->VirtualAddress, end = start + text->Misc.VirtualSize;
    const UINTN dataStart = data->VirtualAddress, dataEnd = dataStart + data->Misc.VirtualSize;
    const UINTN length = (UINTN)guardEnd - (UINTN)guardStart;
    const UINTN next = (UINTN)guardTableNext - (UINTN)guardStart;
    if (text->Misc.VirtualSize < 512 || data->Misc.VirtualSize < 8 || dataStart < end ||
        length > 256 || next < 4 || next > length) return;

    UINTN site = 0, table = 0;
    const UINTN prefix = sizeof(finalize) + 4 + sizeof(load) + 4 + sizeof(calculation);
    for (UINTN i = start + prefix; i + 17 <= end; ++i) {
        if (base[i] != compare[0] || !matches(base+i, compare, sizeof(compare))) continue;
        UINTN calc = i - sizeof(calculation);
        if (!matches(base+i-prefix, finalize, sizeof(finalize)) ||
            !matches(base+calc-4-sizeof(load), load, sizeof(load)) ||
            !matches(base+calc, calculation, sizeof(calculation)) ||
            !matches(base+i+10, success, sizeof(success))) continue;
        INT32 disp, labelDisp;
        bs->CopyMem(&disp, base+calc-4, sizeof(disp));
        bs->CopyMem(&labelDisp, base+i+13, sizeof(labelDisp));
        UINTN slot = calc + disp;
        UINTN name = i + 17 + labelDisp;
        UINTN error = i + 10 + (INT8)base[i+9];
        if (slot < dataStart || slot > dataEnd - 8 || (slot & 7) ||
            name < start || name > end - sizeof(label) || !matches(base+name, label, sizeof(label)) ||
            error <= i + 10 || error > end - sizeof(failure) || !matches(base+error, failure, sizeof(failure))) continue;
        if (site) return;
        site = i;
        table = slot;
    }
    if (!site) return;

    // Use only empty padding at the end of this image's executable section.
    UINTN code = end - 256;
    for (UINTN i = code; i < end; ++i) if (base[i]) return;
    UINT8 body[256];
    bs->CopyMem(body, (VOID *)guardStart, length);
    INT32 tableDisp = (INT32)(table - (code + next));
    bs->CopyMem(body+next-4, &tableDisp, sizeof(tableDisp));
    bs->CopyMem(base+code, body, length);
    if (!matches(base+code, body, length)) return;
    UINT8 call[] = {0xe8,0,0,0,0,0x90,0x90,0x90};
    INT32 callDisp = (INT32)(code - (site + 5));
    bs->CopyMem(call+1, &callDisp, sizeof(callDisp));
    bs->CopyMem(base+site, call, sizeof(call));
}

static VOID inspect(EFI_BOOT_SERVICES *bs, EFI_LOADED_IMAGE_PROTOCOL *image) {
    UINT8 *base = image->ImageBase;
    UINTN size = image->ImageSize;
    if (!base || size < 4096 || size > MAX_INT32) return;
    EFI_IMAGE_DOS_HEADER *dos = (VOID *)base;
    if (dos->e_magic != EFI_IMAGE_DOS_SIGNATURE || dos->e_lfanew > size - sizeof(EFI_IMAGE_NT_HEADERS64)) return;
    EFI_IMAGE_NT_HEADERS64 *pe = (VOID *)(base + dos->e_lfanew);
    if (pe->Signature != EFI_IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_X64 ||
        pe->OptionalHeader.Magic != EFI_IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe->OptionalHeader.Subsystem != EFI_IMAGE_SUBSYSTEM_EFI_APPLICATION ||
        pe->FileHeader.SizeOfOptionalHeader != sizeof(pe->OptionalHeader) ||
        dos->e_lfanew + sizeof(*pe) + pe->FileHeader.NumberOfSections * sizeof(EFI_IMAGE_SECTION_HEADER) > size) return;
    EFI_IMAGE_SECTION_HEADER *section = (VOID *)(pe + 1), *text = NULL, *data = NULL;
    for (UINTN i = 0; i < pe->FileHeader.NumberOfSections; ++i, ++section) {
        if ((UINTN)section->VirtualAddress + section->Misc.VirtualSize > size) return;
        if (matches(section->Name, ".text\0\0", 8) && (section->Characteristics & EFI_IMAGE_SCN_MEM_EXECUTE)) text = section;
        if (matches(section->Name, ".data\0\0", 8)) data = section;
    }
    if (text && data) patch(bs, base, text, data);
}

static VOID EFIAPI loaded(EFI_EVENT event, VOID *context) {
    (void)event;
    EFI_SYSTEM_TABLE *st = context;
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_RUNTIME_SERVICES *rt = st->RuntimeServices;
    EFI_HANDLE handle;
    for (;;) {
        UINTN size = sizeof(handle);
        if (EFI_ERROR(bs->LocateHandle(ByRegisterNotify, NULL, registration, &size, &handle))) return;
        EFI_LOADED_IMAGE_PROTOCOL *image;
        if (EFI_ERROR(bs->HandleProtocol(handle, &loadedGuid, (VOID **)&image)) || image->ImageCodeType != EfiLoaderCode) continue;
        if ((present(rt, L"boot-signature") && present(rt, L"boot-image-key")) || present(rt, L"boot-switch-vars"))
            inspect(bs, image);
    }
}

// Keep a base relocation for firmware loaders that require it.
static EFI_EVENT_NOTIFY volatile notify = loaded;
EFI_STATUS EFIAPI UefiMain(EFI_HANDLE image, EFI_SYSTEM_TABLE *st) {
    (void)image;
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_EVENT event;
    EFI_STATUS status = bs->CreateEvent(EVT_NOTIFY_SIGNAL, TPL_CALLBACK, notify, st, &event);
    if (EFI_ERROR(status)) return status;
    status = bs->RegisterProtocolNotify(&loadedGuid, event, &registration);
    if (EFI_ERROR(status)) bs->CloseEvent(event);
    return status;
}
