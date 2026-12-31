import argparse
import hashlib
import json
import plistlib
import shutil
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parent
CACHE = ROOT / '.cache'
DIST = ROOT / 'dist'
EFI = DIST / 'EFI'
OC = EFI / 'OC'

OPENCORE_FILES = (
    'BOOT/BOOTx64.efi',
    'BOOT/.contentFlavour',
    'BOOT/.contentVisibility',
    'OC/OpenCore.efi',
    'OC/Drivers/OpenRuntime.efi',
)


def fetch(name: str, package: dict) -> Path:
    expected_hash = package['sha256']
    cache_path = CACHE / expected_hash
    cached = cache_path.is_file()

    if cached:
        data = cache_path.read_bytes()
    else:
        print('Downloading', name, flush=True)
        with urlopen(package['url'], timeout=60) as response:
            data = response.read()

    if hashlib.sha256(data).hexdigest() != expected_hash:
        raise SystemExit(f'{name}: SHA-256 mismatch')

    if not cached:
        cache_path.write_bytes(data)

    return cache_path


def load_amd_patches(path: Path) -> list:
    patches = plistlib.loads(path.read_bytes())['Kernel']['Patch']

    for patch in patches:
        if 'Force cpuid_cores_per_package' in patch['Comment']:
            # AMD Vanilla expects the physical core count (6 on the 5600U) in byte 1.
            replacement = bytearray(patch['Replace'])
            replacement[1] = 6
            patch['Replace'] = bytes(replacement)

        # The upstream CPU family patch has a trailing space in _cpuid_set_info.
        patch['Base'] = patch['Base'].rstrip()

    return patches


def build_config(patches_path: Path) -> dict:
    config = plistlib.loads((ROOT / 'config.plist').read_bytes())
    config['Kernel']['Patch'] = load_amd_patches(patches_path)

    identity_path = ROOT / 'identity.plist'
    if identity_path.exists():
        identity = plistlib.loads(identity_path.read_bytes())
        platform = config['PlatformInfo']['Generic']
        for key in ('MLB', 'ROM', 'SystemSerialNumber', 'SystemUUID'):
            platform[key] = identity[key]

    return config


def install_opencore(archive_path: Path) -> None:
    with ZipFile(archive_path) as archive:
        for path in OPENCORE_FILES:
            destination = EFI / path
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(archive.read('X64/EFI/' + path))


def install_kexts(archive_path: Path, bundles: list) -> None:
    with ZipFile(archive_path) as archive:
        for bundle in bundles:
            # Drop the release-specific prefix, but keep the entire .kext bundle.
            prefix = bundle + '/'
            destination = OC / 'Kexts' / Path(bundle).name

            for member in archive.infolist():
                if member.is_dir() or not member.filename.startswith(prefix):
                    continue

                relative_path = member.filename[len(prefix):]
                target = destination / relative_path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(archive.read(member))


def assemble_efi(packages: dict, files: dict) -> None:
    if EFI.exists():
        shutil.rmtree(EFI)

    install_opencore(files['OpenCore'])
    shutil.copyfile(files['HfsPlus.efi'], OC / 'Drivers/HfsPlus.efi')

    with ZipFile(files['PrebuiltBinaries']) as archive:
        archive.extractall(OC)

    for name, package in packages.items():
        if 'kexts' in package:
            install_kexts(files[name], package['kexts'])


def apply_local_overrides() -> None:
    local = ROOT / 'local'
    for folder, pattern in (('ACPI', '*.aml'), ('Drivers', '*.efi'), ('Kexts', '*.kext')):
        for source in sorted((local / folder).glob(pattern)):
            destination = OC / folder / source.name
            print('Local override:', source.relative_to(ROOT))
            if folder == 'Kexts':
                # Replace the entire bundle so removed plugins don't survive an update.
                if destination.exists():
                    shutil.rmtree(destination)
                shutil.copytree(source, destination)
            else:
                shutil.copyfile(source, destination)


def validate_efi(config: dict) -> None:
    sections = (
        ('ACPI', config['ACPI']['Add']),
        ('Drivers', config['UEFI']['Drivers']),
    )
    for folder, entries in sections:
        for entry in entries:
            if not entry['Enabled']:
                continue

            path = OC / folder / entry['Path']
            if not path.is_file():
                raise SystemExit(f'Missing {path}')

    for entry in config['Kernel']['Add']:
        if not entry['Enabled']:
            continue

        bundle = OC / 'Kexts' / entry['BundlePath']
        # Codeless kexts have an Info.plist but no executable.
        for key in ('PlistPath', 'ExecutablePath'):
            if entry[key] and not (bundle / entry[key]).is_file():
                raise SystemExit(f'Missing {bundle / entry[key]}')


def main() -> None:
    parser = argparse.ArgumentParser(description='Build the OpenCore EFI package.')
    parser.add_argument(
        '--use-local', action='store_true',
        help='Override ACPI tables, EFI drivers, and kernel extensions with files from local/.',
    )
    args = parser.parse_args()

    packages = json.loads((ROOT / 'dependencies.json').read_bytes())
    CACHE.mkdir(exist_ok=True)
    files = {}
    for name, package in packages.items():
        files[name] = fetch(name, package)

    config = build_config(files['patches.plist'])
    assemble_efi(packages, files)
    if args.use_local:
        apply_local_overrides()
    validate_efi(config)

    with (OC / 'config.plist').open('wb') as output:
        plistlib.dump(config, output, sort_keys=False)

    archive = shutil.make_archive(
        str(DIST / 'Lenovo-82CY-Hackintosh'), 'zip', root_dir=DIST, base_dir='EFI'
    )
    print(archive)


if __name__ == '__main__':
    main()
