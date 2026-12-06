#!/usr/bin/env python3
#
#  verify.py
#  SimpleHDA
#
#  Created by laobamac on 2026/8/17.
#  Copyright © 2026 laobamac. All rights reserved.
#
import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import struct
import subprocess
import zlib

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--source', action='store_true')
parser.add_argument('--configuration', choices=('Debug', 'Release'))
args = parser.parse_args()

def require(condition, message):
    if not condition:
        raise SystemExit(message)

source_info = plistlib.loads((root / 'Info.plist').read_bytes())
version = source_info['CFBundleVersion']
if args.source:
    manifest = json.loads((root / 'Resources/AppleHDA.json').read_text())
    bundle = root / 'Resources/AppleHDA.kext'
    paths = {p.relative_to(bundle).as_posix(): p for p in bundle.rglob('*') if p.is_file()}
    require(set(paths) == set(manifest['files']), 'AppleHDA payload file list differs')
    for name, expected in manifest['files'].items():
        require(hashlib.sha256(paths[name].read_bytes()).hexdigest() == expected, f'AppleHDA checksum differs: {name}')
    for name in ('AppleHDA.kext', 'AppleHDA.kext/Contents/PlugIns/AppleHDAHALPlugIn.bundle'):
        subprocess.run(['codesign', '--verify', '--deep', '--strict', str(root / 'Resources' / name)], check=True)
    print(f'Verified original AppleHDA payload: {len(paths)} files')
    dsp_root = root / 'Resources/GoldenGate'
    dsp = json.loads(dsp_root.with_suffix('.json').read_text())
    for name, expected in dsp['files'].items():
        require(hashlib.sha256((dsp_root / name).read_bytes()).hexdigest() == expected, f'DSP checksum differs: {name}')
    hooks = {
        bundle / 'Contents/MacOS/AppleHDA': ['__ZN14AppleHDADriver18layoutLoadCallbackEjiPKvjPv',
            '__ZN14AppleHDADriver20platformLoadCallbackEjiPKvjPv',
            '__ZN20AppleHDACodecGeneric38initializePinConfigDefaultFromOverrideEP9IOService',
            '__ZN14AppleHDADriver23performPowerStateChangeE24_IOAudioDevicePowerStateS0_Pj'],
        bundle / 'Contents/PlugIns/AppleHDAController.kext/Contents/MacOS/AppleHDAController': ['__ZN18AppleHDAController5startEP9IOService'],
        bundle / 'Contents/PlugIns/IOHDAFamily.kext/Contents/MacOS/IOHDAFamily': ['__ZN16IOHDACodecDevice11executeVerbEtttPjb']}
    for binary, required in hooks.items():
        symbols = subprocess.check_output(['nm', '-arch', 'x86_64', str(binary)], text=True)
        for name in required:
            require(any(line.split()[-1:] == [name] and ' U ' not in line for line in symbols.splitlines()), f'Missing AppleHDA hook: {name}')
if args.configuration:
    bundle = root / 'Build' / args.configuration / 'SimpleHDA.kext'
    info = plistlib.loads((bundle / 'Contents/Info.plist').read_bytes())
    require(info['CFBundleVersion'] == version == info['CFBundleShortVersionString'], 'Built version differs')
    require(info['OSBundleLibraries'] == source_info['OSBundleLibraries'], 'Built dependency requirements differ')
    require(info['CFBundleIdentifier'] == 'cn.laobamac.SimpleHDA', 'Built identifier differs')
    require(info['IOKitPersonalities']['SimpleHDA']['IOResourceMatch'] == 'IOKit', 'Incorrect startup match')
    require(info['IOKitPersonalities']['SimpleHDA']['IOProviderClass'] == 'IOResources', 'Incorrect startup provider')
    binary = bundle / 'Contents/MacOS/SimpleHDA'
    data = binary.read_bytes()
    require(len(data) >= 32 and struct.unpack_from('<I', data)[0] == 0xfeedfacf, 'Expected thin Mach-O')
    require(struct.unpack_from('<I', data, 4)[0] == 0x1000007, 'Expected x86_64')
    require(struct.unpack_from('<I', data, 12)[0] == 0xb, 'Expected kernel extension')
    require(b'cn.laobamac.SimpleHDA\0' in data and version.encode() + b'\0' in data, 'Missing kmod metadata')
    dsp_root = root / 'Resources/GoldenGate'
    for name in ('OSvKernDSPLib', 'vecLib'):
        payload = dsp_root / f'{name}.kext/Contents/MacOS/{name}'
        require(payload.read_bytes() in data, f'Missing embedded DSP library: {name}')
    symbols = subprocess.check_output(['nm', '-g', str(binary)], text=True)
    for name in ('_SimpleHDA_kern_start', '_SimpleHDA_kern_stop', '_kmod_info'):
        require(any(line.split()[-1:] == [name] and ' U ' not in line for line in symbols.splitlines()), f'Missing startup symbol: {name}')
    build = root / 'Build' / args.configuration
    manifest = json.loads((build / 'PayloadManifest.json').read_text())
    require(manifest['configuration'] == args.configuration, 'Payload configuration differs')
    require(len(manifest['modules']) == 8, 'Incorrect backend payload count')
    require(sum(m['backend'] == 'native' for m in manifest['modules']) == 7, 'Incorrect native payload count')
    require(sum(m['backend'] == 'voodoo' for m in manifest['modules']) == 1, 'Incorrect direct payload count')
    for module in manifest['modules']:
        path = root / module['source'] if module['backend'] == 'voodoo' else (
            root / 'Resources/GoldenGate' / module['source'] if module['native_fallback'] else
            root / 'Resources/AppleHDA.kext' / module['source'])
        image = path.read_bytes()
        require(hashlib.sha256(image).hexdigest() == module['x86_64_sha256'], f'Payload image changed: {module["identifier"]}')
        require(image in data, f'Missing embedded backend image: {module["identifier"]}')
    vd = root / 'Build/Backends' / args.configuration / 'SimpleHDAVoodoo.kext/Contents'
    vd_info = plistlib.loads((vd / 'Info.plist').read_bytes())
    require(vd_info['CFBundleIdentifier'] == 'org.voodoo.driver.VoodooHDA', 'Incorrect VoodooHDA module identity')
    require('com.apple.iokit.IOAudioFamily' in vd_info['OSBundleLibraries'], 'Direct backend must use the system IOAudioFamily')
    require('as.vit9696.Lilu' not in vd_info['OSBundleLibraries'], 'Direct backend unexpectedly links Lilu')
    personality = vd_info['IOKitPersonalities']['SimpleHDAVoodoo']
    require('IONameMatch' not in personality and personality['IOPCIClassMatch'] == '0x04010000&0xfffd0000', 'Incorrect direct PCI matching')
    require(personality['NodesToPatch'] == [], 'Example node patches must not be active')
    vd_binary = vd / 'MacOS/SimpleHDAVoodoo'
    vd_data = vd_binary.read_bytes()
    require(struct.unpack_from('<IIII', vd_data)[:2] == (0xfeedfacf, 0x1000007), 'Direct backend must be thin x86_64')
    require(struct.unpack_from('<I', vd_data, 12)[0] == 0xb, 'Direct backend must be a kernel extension')
    _, _, _, _, command_count, command_size, _, _ = struct.unpack_from('<IIIIIIII', vd_data)
    command_offset, first_section = 32, len(vd_data)
    for _ in range(command_count):
        command, size = struct.unpack_from('<II', vd_data, command_offset)
        if command == 0x19:
            section_count = struct.unpack_from('<I', vd_data, command_offset + 64)[0]
            for index in range(section_count):
                section_offset = struct.unpack_from('<I', vd_data, command_offset + 72 + 80 * index + 48)[0]
                if section_offset: first_section = min(first_section, section_offset)
        command_offset += size
    require(first_section - (32 + command_size) >= 72, 'Direct backend lacks space for the runtime branch-stub segment')
    vd_symbols = subprocess.check_output(['nm', str(vd_binary)], text=True)
    defined = {line.split()[-1] for line in vd_symbols.splitlines() if line.split() and ' U ' not in line}
    for name in ('_kmod_info', '_SimpleHDAVoodoo_start', '_SimpleHDAVoodoo_stop'):
        require(name in defined, f'Missing direct backend startup symbol: {name}')
    require('__ZN13IOAudioDevice9metaClassE' not in defined and '__ZN13IOAudioEngine9metaClassE' not in defined,
            'Direct backend defines a duplicate system IOAudioFamily')
    alc = json.loads((build / 'ALCManifest.json').read_text())
    versions = json.loads((root / 'VendorVersions.json').read_text())
    require(alc['commit'] == versions['AppleALC']['commit'] and alc['payload_kernel'] == 24, 'Incorrect AppleALC profile')
    require(len(alc['codecs']) == 110 and alc['pin_configurations'] == 663, 'Incomplete AppleALC configuration database')
    checked_resources = set()
    for item in alc['resources']:
        key = (item['codec'], item['name'])
        if key in checked_resources: continue
        checked_resources.add(key)
        packed = (root / 'Generated/ALC/Resources' / item['codec'] / item['name']).read_bytes()
        require(hashlib.sha256(packed).hexdigest() == item['sha256'], f'Changed ALC resource: {key}')
        xml = zlib.decompress(packed)
        plistlib.loads(b'<?xml version="1.0"?><plist version="1.0">' + xml + b'</plist>')
        require(packed in data, f'Missing compiled ALC resource: {key}')
    pins = plistlib.loads((root / 'Vendor/AppleALC/Resources/PinConfigs.kext/Contents/Info.plist').read_bytes())['IOKitPersonalities']['as.vit9696.AppleALC']['HDAConfigDefault']
    require(plistlib.dumps({'HDAConfigDefault': pins}, fmt=plistlib.FMT_XML) in data, 'Missing resident ALC pin configurations')
    direct = json.loads((build / 'VoodooManifest.json').read_text())
    require(direct['commit'] == versions['VoodooHDA']['commit'], 'Incorrect VoodooHDA revision')
    require(direct['pin_source_sha256'] == alc['pin_configurations_sha256'], 'Backends use different pin databases')
    require(direct['pin_entries'] == len({(p['CodecID'] & 0xffffffff, p['LayoutID']) for p in pins}), 'Incomplete direct pin database')
    require(not (bundle / 'Contents/PlugIns').exists(), 'Backends must be selected by the runtime loader')
    subprocess.run(['plutil', '-lint', str(bundle / 'Contents/Info.plist')], check=True)
    subprocess.run(['plutil', '-lint', str(vd / 'Info.plist')], check=True)
    report = {'configuration': args.configuration, 'version': version, 'architecture': 'x86_64',
              'backend_images': len(manifest['modules']), 'codec_profiles': len(alc['codecs']),
              'resource_files': len(checked_resources), 'resource_mappings': len(alc['resources']),
              'pin_configurations': len(pins), 'direct_pin_entries': direct['pin_entries'],
              'patch_profile': alc['patch_profile'], 'hardware_audio_verified': False,
              'source_revisions': versions,
              'binary_sha256': hashlib.sha256(data).hexdigest()}
    (build / 'Verification.json').write_text(json.dumps(report, sort_keys=True, indent=2) + '\n')
    print(f'Verified {args.configuration}: cn.laobamac.SimpleHDA {version}')
if not args.source and not args.configuration:
    parser.error('Specify --source or --configuration')
