#!/usr/bin/env python3
#
#  prepare_alc.py
#  SimpleHDA
#
#  Created by laobamac on 2026/12/6.
#  Copyright © 2026 laobamac. All rights reserved.
#
import hashlib
import json
from pathlib import Path
import plistlib
import re
import struct
import subprocess
import zlib

root = Path(__file__).resolve().parents[1]
vendor = root / 'Vendor/AppleALC'
output = root / 'Generated/ALC'
output.mkdir(parents=True, exist_ok=True)

def write(path, data):
    data = data.encode() if isinstance(data, str) else data
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)

def replace(text, before, after, count=1):
    if text.count(before) != count:
        raise SystemExit(f'Unsupported AppleALC source: {before[:100]}')
    return text.replace(before, after)

def header(name):
    return f'//\n//  {name}\n//  SimpleHDA\n//\n//  Created by laobamac on 2026/12/6.\n//  Copyright © 2026 laobamac. All rights reserved.\n//\n'

manifest = {'commit': json.loads((root / 'VendorVersions.json').read_text())['AppleALC']['commit'],
            'payload_kernel': 24, 'codecs': [], 'resources': []}
origin = json.loads((root / 'Resources/AppleHDA.json').read_text())
if origin['version'] != '600.2' or '24H23' not in origin['origin']:
    raise SystemExit('AppleHDA payload needs a new ALC compatibility profile')
def thin(path):
    data = path.read_bytes()
    if data[:4] == b'\xca\xfe\xba\xbe':
        for index in range(struct.unpack_from('>I', data, 4)[0]):
            cpu, _, offset, size, _ = struct.unpack_from('>IIIII', data, 8 + index * 20)
            if cpu == 0x1000007: return data[offset:offset + size]
        raise SystemExit(f'No x86_64 image: {path}')
    if data[:4] != b'\xcf\xfa\xed\xfe': raise SystemExit(f'Unsupported payload image: {path}')
    return data
payload = root / 'Resources/AppleHDA.kext/Contents'
images = {'AppleHDA': thin(payload / 'MacOS/AppleHDA'),
          'AppleHDAController': thin(payload / 'PlugIns/AppleHDAController.kext/Contents/MacOS/AppleHDAController'),
          'IOHDAFamily': thin(payload / 'PlugIns/IOHDAFamily.kext/Contents/MacOS/IOHDAFamily')}
profile = []
def profile_patches(owner, patches):
    simulated = dict(images)
    selected = []
    for index, patch in enumerate(patches):
        target = patch['Name']
        record = {'owner': owner, 'index': index, 'target': target}
        if target not in images:
            record['status'] = 'host-target'
        elif int(patch.get('MinKernel', 0)) > 24 or (int(patch.get('MaxKernel', 0)) and int(patch['MaxKernel']) < 24):
            record['status'] = 'other-payload-version'
        elif patch['Find'] == b'NVDA':
            record['status'] = 'dynamic-controller-id'
        else:
            count = simulated[target].count(patch['Find'])
            record.update({'matches': count, 'requested': patch.get('Count', 0)})
            if count == 0:
                record['status'] = 'not-in-payload'
            else:
                record['status'] = 'matched'
                patch = dict(patch)
                patch['Count'] = min(count, patch.get('Count', 0) or count)
                record['profile_count'] = patch['Count']
                simulated[target] = simulated[target].replace(patch['Find'], patch['Replace'], patch.get('Count', 0) or -1)
        profile.append(record)
        if record['status'] not in ('other-payload-version', 'not-in-payload'):
            selected.append(patch)
    return selected
for name in ('Vendors.plist', 'Kexts.plist'):
    write(output / 'Resources' / name, (vendor / 'Resources' / name).read_bytes())
controllers = plistlib.loads((vendor / 'Resources/Controllers.plist').read_bytes())
for item in controllers:
    item['Patches'] = profile_patches(item['Name'], item.get('Patches', []))
write(output / 'Resources/Controllers.plist', plistlib.dumps(controllers))
for source in sorted((vendor / 'Resources').glob('*/Info.plist')):
    info = plistlib.loads(source.read_bytes())
    if 'CodecID' not in info:
        continue
    info['Patches'] = profile_patches(source.parent.name, info.get('Patches', []))
    write(output / 'Resources' / source.parent.name / source.name, plistlib.dumps(info))
    manifest['codecs'].append({'directory': source.parent.name, 'codec': info['CodecID'], 'vendor': info['Vendor']})
    for kind in ('Layouts', 'Platforms'):
        for item in info.get('Files', {}).get(kind, []):
            name = item['Path']
            if Path(name).name != name or not name.endswith('.xml.zlib'):
                raise SystemExit(f'Invalid ALC resource path: {name}')
            xml = source.parent / name.removesuffix('.zlib')
            raw = xml.read_bytes()
            if raw.lstrip().startswith(b'<?xml'):
                raw = plistlib.dumps(plistlib.loads(raw), fmt=plistlib.FMT_XML).split(b'<plist version="1.0">\n', 1)[1].rsplit(b'</plist>', 1)[0]
            plistlib.loads(b'<?xml version="1.0"?><plist version="1.0">' + raw + b'</plist>')
            compressed = zlib.compress(raw, 9)
            write(output / 'Resources' / source.parent.name / name, compressed)
            manifest['resources'].append({'codec': source.parent.name, 'name': name, 'layout': item['Id'],
                                           'kind': kind, 'min_kernel': item.get('MinKernel', 0),
                                           'max_kernel': item.get('MaxKernel', 0), 'size': len(compressed),
                                           'sha256': hashlib.sha256(compressed).hexdigest()})

converter = (vendor / 'ResourceConverter/main.mm').read_text()
converter = replace(converter, 'for (NSString *kextName in kexts)', 'for (NSString *kextName in [[kexts allKeys] sortedArrayUsingSelector:@selector(compare:)])')
converter = replace(converter, 'for (NSString *dictKey in vendors)', 'for (NSString *dictKey in [[vendors allKeys] sortedArrayUsingSelector:@selector(compare:)])')
converter = replace(converter, 'for (NSString *entry in entries)', 'for (NSString *entry in [entries sortedArrayUsingSelector:@selector(compare:)])')
write(output / 'ResourceConverter.mm', converter)
tool = output / 'ResourceConverter'
stamp = hashlib.sha256(converter.encode() + subprocess.check_output(['xcrun', '--show-sdk-path'])).hexdigest()
stamp_path = output / 'ResourceConverter.sha256'
if not tool.is_file() or not stamp_path.is_file() or stamp_path.read_text() != stamp:
    subprocess.run(['xcrun', 'clang++', '-std=c++17', '-O2', '-Wno-deprecated-declarations',
                    '-framework', 'Foundation', str(output / 'ResourceConverter.mm'), '-o', str(tool)], check=True)
    stamp_path.write_text(stamp)
generated = output / 'kern_resources.cpp.tmp'
subprocess.run([str(tool), str(output / 'Resources'), str(generated)], check=True)
write(output / 'kern_resources.cpp', generated.read_bytes())
generated.unlink()
for name in ('kern_resources.hpp', 'kern_alc.hpp'):
    text = (vendor / 'AppleALC' / name).read_text()
    if name == 'kern_alc.hpp':
        text = replace(text, 'void init();', 'bool init();')
    write(output / name, text)

code = (vendor / 'AppleALC/kern_alc.cpp').read_text()
code = replace(code, '#include "kern_alc.hpp"', '#include "kern_alc.hpp"\n#include "SHDAALC.hpp"\n#include "SHDAOptions.hpp"')
begin = code.index('void AlcEnabler::init() {')
end = code.index('void AlcEnabler::deinit()', begin)
code = code[:begin] + '''bool AlcEnabler::init() {
    auto error = lilu.onPatcherLoad([](void *user, KernelPatcher &) {
        if (shda::embeddedALCEnabled()) static_cast<AlcEnabler *>(user)->updateProperties();
    }, this);
    if (error != LiluAPI::Error::NoError) return false;
    ADDPR(kextList)[KextIdAppleHDAPlatformDriver].switchOff();
    error = lilu.onKextLoad(ADDPR(kextList), ADDPR(kextListSize),
        [](void *user, KernelPatcher &patcher, size_t index, mach_vm_address_t address, size_t size) {
            if (shda::embeddedALCEnabled()) static_cast<AlcEnabler *>(user)->processKext(patcher, index, address, size);
        }, this);
    if (error != LiluAPI::Error::NoError) return false;
    if (checkKernelArgument("-alcdhost")) {
        error = lilu.onEntitlementRequest([](void *user, task_t task, const char *entitlement, OSObject *&original) {
            if (shda::embeddedALCEnabled()) static_cast<AlcEnabler *>(user)->handleAudioClientEntitlement(task, entitlement, original);
        }, this);
    }
    return error == LiluAPI::Error::NoError;
}

''' + code[end:]
code = replace(code, 'auto hdaPlaneName = hdaService->getName();',
               'shda::normalizeLayoutProperty(hdaService, "layout-id");\n\tshda::normalizeLayoutProperty(hdaService, "alc-layout-id");\n\tauto hdaPlaneName = hdaService->getName();')
code = replace(code, 'lilu_get_boot_args("alcid", &layout, sizeof(layout))', 'shda::layoutOverride(layout)')
code = replace(code, 'hdaService->setProperty("alc-layout-id", &layout, sizeof(layout));',
               'hdaService->setProperty("alc-layout-id", &layout, sizeof(layout));\n\t\t\tshda::recordLayout(hdaService, layout, "boot-argument");')
code = replace(code, 'DBGLOG("alc", "found apple alc-layout-id %u property", alcId);',
               'DBGLOG("alc", "found apple alc-layout-id %u property", alcId);\n\t\t\t\tshda::recordLayout(hdaService, alcId, "alc-layout-id");')
code = replace(code, 'hdaService->setProperty("alc-layout-id", &alcId, sizeof(alcId));',
               'hdaService->setProperty("alc-layout-id", &alcId, sizeof(alcId));\n\t\t\t\t\tshda::recordLayout(hdaService, alcId, "layout-id");')
code = replace(code, 'auto alcSelf = ADDPR(selfInstance);', 'auto alcSelf = shda::alcConfiguration();')
code = replace(code, 'alcSelf->getProperty("HDAConfigDefault")', 'alcSelf->getObject("HDAConfigDefault")')
code = replace(code, 'KernelPatcher::compatibleKernel(fi.minKernel, fi.maxKernel)',
               'shda::compatibleALCResource(fi.minKernel, fi.maxKernel)', 3)
code = replace(code, 'patcher.compatibleKernel(patch.minKernel, patch.maxKernel)', 'shda::compatibleALCPatch(patch)')
code = replace(code, 'patcher.applyLookupPatch(&patch.patch);', 'shda::applyALCPatch(patcher, patch);')
code = replace(code, '&ADDPR(controllerMod)[mod].name', 'ADDPR(controllerMod)[mod].name', 3)
code = replace(code, 'insertController(ven, dev, rev, ControllerModInfo::PlatformAny, nullptr != sect->getProperty("no-controller-patch"), lid, sect);',
               'insertController(ven, dev, rev, nullptr != sect->getProperty("no-controller-patch"), ControllerModInfo::PlatformAny, lid, sect);')
code = replace(code, 'IOService *AlcEnabler::gfxProbe(IOService *ctrl, IOService *provider, SInt32 *score) {',
               'IOService *AlcEnabler::gfxProbe(IOService *ctrl, IOService *provider, SInt32 *score) {\n\tif (!shda::embeddedALCEnabled()) return FunctionCast(gfxProbe, callbackAlc->orgGfxProbe)(ctrl, provider, score);')
code = replace(code, 'bool AlcEnabler::AppleHDAController_start(IOService* service, IOService* provider)\n{',
               'bool AlcEnabler::AppleHDAController_start(IOService* service, IOService* provider)\n{\n\tif (!shda::embeddedALCEnabled()) return false;')
code = replace(code, 'return FunctionCast(AppleHDAController_start, callbackAlc->orgAppleHDAController_start)(service, provider);',
               'provider->setProperty("SimpleHDABackend", "native");\n\tconst bool started = FunctionCast(AppleHDAController_start, callbackAlc->orgAppleHDAController_start)(service, provider);\n\tservice->setProperty("SimpleHDAControllerStarted", started);\n\treturn started;')
code = replace(code, 'if (controllers[codecs[i]->controller]->layout > 0) {',
               'if (controllers[codecs[i]->controller]->layout > 0 && shda::belongsToController(hdaCodec, controllers[codecs[i]->controller]->detect)) {')
code = replace(code, '\t\tif (suitable)\n\t\t\ti++;', '''        if (suitable) {
            const auto controller = controllers[codecs[i]->controller];
            suitable = shda::validateALCLayout(controller->detect, codecs[i]->info, controller->layout,
                (static_cast<uint32_t>(codecs[i]->vendor) << 16) | codecs[i]->codec, codecs[i]->revision);
        }
        if (suitable)
            i++;''')
code = replace(code, '\t\t\t\t\tresult = kOSReturnSuccess;',
               '\t\t\t\t\tresult = kOSReturnSuccess;\n\t\t\t\t\tshda::recordALCResource(controllers[codecs[i]->controller]->detect, type == Resource::Layout, fi.layout);')
write(output / 'kern_alc.cpp', code)

pins_source = vendor / 'Resources/PinConfigs.kext/Contents/Info.plist'
pins = plistlib.loads(pins_source.read_bytes())['IOKitPersonalities']['as.vit9696.AppleALC']['HDAConfigDefault']
pin_xml = plistlib.dumps({'HDAConfigDefault': pins}, fmt=plistlib.FMT_XML).decode()
write(output / 'PinConfigs.cpp', header('PinConfigs.cpp') + '#include "SHDAALC.hpp"\nnamespace shda {\nconst char alcPinConfiguration[] = R"shda(' + pin_xml + ')shda";\n}\n')
manifest['pin_configurations'] = len(pins)
manifest['pin_configurations_sha256'] = hashlib.sha256(pins_source.read_bytes()).hexdigest()
manifest['payload_sha256'] = {name: hashlib.sha256(data).hexdigest() for name, data in images.items()}
manifest['patch_profile'] = {status: sum(p['status'] == status for p in profile) for status in sorted({p['status'] for p in profile})}
write(output / 'PatchProfile.json', json.dumps(profile, sort_keys=True, indent=2) + '\n')
write(output / 'Manifest.json', json.dumps(manifest, sort_keys=True, indent=2) + '\n')
print(f'Prepared AppleALC: {len(manifest["codecs"])} codecs, {len(manifest["resources"])} resource mappings, {len(pins)} pin configurations')
