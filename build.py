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


def fetch(name, package):
    digest = package['sha256']
    path = CACHE / digest if 'url' in package else ROOT / 'build' / name
    if path.is_file():
        data = path.read_bytes()
    elif 'url' in package:
        print('Downloading', name, flush=True)
        with urlopen(package['url'], timeout=60) as response:
            data = response.read()
    else:
        raise SystemExit(f'Missing {path}')
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f'{name}: SHA-256 mismatch')
    if not path.exists():
        path.write_bytes(data)
    return path


def amd_patches(path):
    patches = plistlib.loads(path.read_bytes())['Kernel']['Patch']
    for patch in patches:
        if 'Force cpuid_cores_per_package' in patch['Comment']:
            # Ryzen 5 5600U: six physical cores, not twelve threads.
            code = patch['Replace']
            patch['Replace'] = code[:1] + b'\x06' + code[2:]
        patch['Base'] = patch['Base'].rstrip()
    return patches


def install_kexts(archive, bundles):
    with ZipFile(archive) as z:
        for bundle in bundles:
            dest = OC / 'Kexts' / Path(bundle).name
            for member in z.namelist():
                if member.startswith(bundle + '/') and not member.endswith('/'):
                    target = dest / member[len(bundle) + 1:]
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(z.read(member))


def check_files(config):
    for folder, entries in [('ACPI', config['ACPI']['Add']),
                            ('Drivers', config['UEFI']['Drivers'])]:
        for entry in entries:
            if entry['Enabled'] and not (OC / folder / entry['Path']).is_file():
                raise SystemExit(f"Missing {folder}/{entry['Path']}")
    for entry in config['Kernel']['Add']:
        if entry['Enabled']:
            bundle = OC / 'Kexts' / entry['BundlePath']
            for key in ('PlistPath', 'ExecutablePath'):
                if entry[key] and not (bundle / entry[key]).is_file():
                    raise SystemExit(f'Missing {bundle / entry[key]}')


def main():
    packages = json.loads((ROOT / 'dependencies.json').read_bytes())
    CACHE.mkdir(exist_ok=True)
    files = {name: fetch(name, package) for name, package in packages.items()}
    config = plistlib.loads((ROOT / 'config.plist').read_bytes())
    config['Kernel']['Patch'] = amd_patches(files['patches.plist'])
    identity = ROOT / 'identity.plist'
    if identity.exists():
        values = plistlib.loads(identity.read_bytes())
        for key in ('MLB', 'ROM', 'SystemSerialNumber', 'SystemUUID'):
            config['PlatformInfo']['Generic'][key] = values[key]

    if EFI.exists():
        shutil.rmtree(EFI)
    (EFI / 'BOOT').mkdir(parents=True)
    (OC / 'Drivers').mkdir(parents=True)
    with ZipFile(files['OpenCore']) as z:
        for path in ('BOOT/BOOTx64.efi', 'BOOT/.contentFlavour', 'BOOT/.contentVisibility',
                     'OC/OpenCore.efi', 'OC/Drivers/OpenRuntime.efi'):
            (EFI / path).write_bytes(z.read('X64/EFI/' + path))
    shutil.copyfile(files['HfsPlus.efi'], OC / 'Drivers/HfsPlus.efi')
    with ZipFile(files['Yoga13s-Components.zip']) as z:
        z.extractall(OC)
    for name, package in packages.items():
        if 'kexts' in package:
            install_kexts(files[name], package['kexts'])
    check_files(config)
    (OC / 'config.plist').write_bytes(plistlib.dumps(config, sort_keys=False))
    print(shutil.make_archive(str(DIST / 'Yoga13s-Sequoia'), 'zip', DIST, 'EFI'))


if __name__ == '__main__':
    main()
