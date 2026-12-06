#!/usr/bin/env python3
#
#  prepare_voodoo.py
#  SimpleHDA
#
#  Created by laobamac on 2026/12/6.
#  Copyright © 2026 laobamac. All rights reserved.
#
import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import re
import subprocess

root = Path(__file__).resolve().parents[1]
vendor = root / 'Vendor/VoodooHDA/tranc'
output = root / 'Generated/Voodoo'
output.mkdir(parents=True, exist_ok=True)
parser = argparse.ArgumentParser()
parser.add_argument('--configuration', choices=('Debug', 'Release'), default='Release')
parser.add_argument('--prepare-only', action='store_true')
args = parser.parse_args()

def write(path, data):
    data = data.encode() if isinstance(data, str) else data
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)

def replace(text, before, after, count=1):
    if text.count(before) != count:
        raise SystemExit(f'Unsupported VoodooHDA source: {before[:100]}')
    return text.replace(before, after)

def header(name):
    return f'//\n//  {name}\n//  SimpleHDA\n//\n//  Created by laobamac on 2026/12/6.\n//  Copyright © 2026 laobamac. All rights reserved.\n//\n'

units = ['VoodooHDADevice.cpp', 'VoodooHDAEngine.cpp', 'VoodooHDAUserClient.cpp',
         'VoodooHDAFramebufferNotifier.cpp', 'NotificationExtra.cpp', 'Parser.cpp', 'Tables.c',
         'AppleAudioClip.cpp', 'PCMBlitterLib.cpp', 'PCMBlitterLibX86.cpp', 'AppleALCPinConfigs.cpp']
for source in sorted(vendor.iterdir()):
    if source.suffix not in ('.h', '.cpp', '.c') or (source.suffix != '.h' and source.name not in units):
        continue
    text = source.read_text()
    if source.name == 'VoodooHDADevice.cpp':
        text = replace(text, '#include "VoodooHDADevice.h"', '#include "VoodooHDADevice.h"\n#include "SHDAVoodoo.hpp"')
        text = replace(text, '\tresult = super::probe(provider, score);', '\tif (!shda::voodooAllowed(provider, this)) return nullptr;\n\tresult = super::probe(provider, score);')
        text = replace(text, 'bool VoodooHDADevice::initHardware(IOService *provider)\n{',
                       'bool VoodooHDADevice::initHardware(IOService *provider)\n{\n\tif (!shda::voodooAllowed(provider, this)) return false;')
        first = text.index('\tmLayoutId = 0;', text.index('IOService *VoodooHDADevice::probe'))
        last = text.index('//done:', first)
        text = text[:first] + '\tmLayoutId = shda::voodooLayout(mPciNub);\n\n' + text[last:]
        text = replace(text, '\t\tNumNodes = NodesToPatch->getCount();',
                       '\t\tNumNodes = NodesToPatch->getCount();\n\t\tif (NumNodes > MAX_NODES) return nullptr;')
        text = replace(text, '\t\t\titer = OSCollectionIterator::withCollection(tmpDict);',
                       '\t\t\tif (!tmpDict) return nullptr;\n\t\t\titer = OSCollectionIterator::withCollection(tmpDict);')
        text = replace(text, '\t\t\t\t\t\t\ttmpUIArray[nArrayCount]= tmpUI32;',
                       '\t\t\t\t\t\t\tif (nArrayCount == HDA_MAX_CONNS) break;\n\t\t\t\t\t\t\ttmpUIArray[nArrayCount]= tmpUI32;')
        text = replace(text, '\t\t\t\t\t\t\t\tif(sscanf(tmpString->getCStringNoCopy(), "0x%08lx", &jj)) {',
                       '\t\t\t\t\t\t\t\tif(tmpString && sscanf(tmpString->getCStringNoCopy(), "0x%08lx", &jj)) {')
        for function, reset in [('suspend', 'false'), ('resume', 'true')]:
            start = text.index(f'bool VoodooHDADevice::{function}()')
            end = text.index('\n}', start) + 2
            part = text[start:end]
            part = replace(part, '\t\treturn false;', '\t\tUNLOCK();\n\t\treturn false;')
            text = text[:start] + part + text[end:]
        text = replace(text, '#define FREE_LOCK(x)\t\tdo { if (x) { IOLockLock(x); IOLockFree(x); (x) = NULL; } } while (0)',
                       '#define FREE_LOCK(x) do { if (x) { IOLockFree(x); (x) = NULL; } } while (0)')
        begin = text.index('DmaMemory *VoodooHDADevice::allocateDmaMemory(')
        end = text.index('\n}', text.index('void VoodooHDADevice::freeDmaMemory(', begin)) + 2
        text = text[:begin] + '''DmaMemory *VoodooHDADevice::allocateDmaMemory(mach_vm_size_t size, const char *description, UInt32 cacheOption)
{
    if (!size || size > 32U * 1024U * 1024U) return nullptr;
    auto memory = new DmaMemory {};
    if (!memory) return nullptr;
    const UInt64 mask = mSupports64Bit ? ~UInt64(HDAC_DMA_ALIGNMENT - 1) : UInt64(UINT32_MAX & ~(HDAC_DMA_ALIGNMENT - 1));
    cacheOption &= kIOMapCacheMask;
    if (!cacheOption) cacheOption = mInhibitCache ? kIOMapInhibitCache : kIOMapDefaultCache;
    memory->md = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut | cacheOption, size, mask);
    if (!memory->md) { delete memory; return nullptr; }
    auto mapper = IOMapper::copyMapperForDevice(mPciNub);
    memory->command = IODMACommand::withSpecification(kIODMACommandOutputHost64,
        mSupports64Bit ? 64 : 32, size, IODMACommand::kMapped, 0, HDAC_DMA_ALIGNMENT, mapper);
    if (mapper) mapper->release();
    UInt64 offset = 0;
    UInt32 count = 1;
    IODMACommand::Segment64 segment {};
    if (!memory->command || memory->command->setMemoryDescriptor(memory->md) != kIOReturnSuccess ||
        memory->command->gen64IOVMSegments(&offset, &segment, &count) != kIOReturnSuccess ||
        count != 1 || segment.fLength < size || offset != size ||
        (segment.fIOVMAddr & (HDAC_DMA_ALIGNMENT - 1)) ||
        (!mSupports64Bit && (segment.fIOVMAddr > UINT32_MAX || size - 1 > UINT32_MAX - segment.fIOVMAddr))) {
        if (memory->command) { memory->command->clearMemoryDescriptor(); memory->command->release(); }
        memory->md->release();
        delete memory;
        return nullptr;
    }
    memory->description = description;
    memory->size = size;
    memory->physAddr = segment.fIOVMAddr;
    memory->virtAddr = reinterpret_cast<IOVirtualAddress>(memory->md->getBytesNoCopy());
    bzero(reinterpret_cast<void *>(memory->virtAddr), size);
    return memory;
}

void VoodooHDADevice::freeDmaMemory(DmaMemory *memory)
{
    if (!memory) return;
    if (memory->command) { memory->command->clearMemoryDescriptor(); memory->command->release(); }
    if (memory->md) memory->md->release();
    delete memory;
}''' + text[end:]
        text = replace(text, '#include <IOKit/IODMACommand.h>', '#include <IOKit/IODMACommand.h>\n#include <IOKit/IOMapper.h>')
        text = replace(text, '\tIOLockLock(mPrefPanelMemoryBufLock);\n\tIOLockFree(mPrefPanelMemoryBufLock);',
                       '\tif (mPrefPanelMemoryBufLock) IOLockFree(mPrefPanelMemoryBufLock);\n\tmPrefPanelMemoryBufLock = nullptr;')
        text = replace(text, '\tresult = true;\ndone:\n\tif (!result)\n\t\tstop(provider);',
                       '\tresult = true;\n\tsetProperty("SimpleHDAControllerStarted", true);\ndone:\n\tif (!result)\n\t\tstop(provider);')
    if source.name == 'Private.h':
        text = replace(text, '\tIOBufferMemoryDescriptor *md;', '\tIOBufferMemoryDescriptor *md;\n\tIODMACommand *command;')
    if source.name in ('VoodooHDADevice.cpp', 'VoodooHDAEngine.cpp', 'VoodooHDAFramebufferNotifier.cpp'):
        text = re.sub(r'\bIOLog\("VoodooHDA DBG:', 'SHDA_VD_DEBUG("VoodooHDA DBG:', text)
        text = '#include "SHDAVoodooLog.hpp"\n' + text
    write(output / source.name, text)

pin_source = root / 'Vendor/AppleALC/Resources/PinConfigs.kext/Contents/Info.plist'
pin_defaults = plistlib.loads(pin_source.read_bytes())['IOKitPersonalities']['as.vit9696.AppleALC']['HDAConfigDefault']
pin_values, extra_verbs, wake_verbs, pin_entries = [], [], [], []
unique = {}
def verbs(data):
    if len(data) % 4:
        raise SystemExit('Unaligned AppleALC verb sequence')
    return [int.from_bytes(data[i:i + 4], 'big') for i in range(0, len(data), 4)]
for item in pin_defaults:
    key = (item['CodecID'] & 0xffffffff, item['LayoutID'])
    unique.setdefault(key, item)
for (codec, layout), item in sorted(unique.items()):
    boot = verbs(item.get('ConfigData', b''))
    wake = verbs(item.get('WakeConfigData', b''))
    defaults = {}
    for command in boot:
        verb = (command >> 8) & 0xfff
        if 0x71c <= verb <= 0x71f:
            node = (command >> 20) & 0xff
            values = defaults.setdefault(node, {})
            values[verb - 0x71c] = command & 0xff
    complete = {nid: sum(values[i] << (i * 8) for i in range(4)) for nid, values in defaults.items() if len(values) == 4}
    extra = [command for command in boot if not (0x71c <= ((command >> 8) & 0xfff) <= 0x71f and ((command >> 20) & 0xff) in complete)]
    entry = [codec, layout, len(pin_values), len(complete), len(extra_verbs), len(extra), len(wake_verbs), len(wake)]
    if any(value > 65535 for value in entry[2:]) or len(complete) > 255:
        raise SystemExit('VoodooHDA pin table exceeds its field sizes')
    for nid, value in sorted(complete.items()):
        device, location = (value >> 20) & 15, (value >> 24) & 63
        name = {0: 2, 1: 7 if location & 0x10 else 1, 2: 5, 3: 11, 4: 6, 5: 6,
                8: 4, 10: 3 if location & 0x10 else 8, 12: 9, 13: 9}.get(device, 0)
        pin_values.append([nid, value, name])
    extra_verbs.extend(extra)
    wake_verbs.extend(wake)
    pin_entries.append(entry)
pin_header = (output / 'AppleALCPinConfigs.h').read_text()
for name, values in [('ALC_PIN_CONFIGS_COUNT', pin_values), ('ALC_EXTRA_VERBS_COUNT', extra_verbs),
                     ('ALC_WAKE_VERBS_COUNT', wake_verbs), ('ALC_CONFIG_ENTRIES_COUNT', pin_entries)]:
    pin_header, count = re.subn(r'(#define\s+' + name + r'\s+)\d+', lambda m: m[1] + str(len(values)), pin_header)
    if count != 1: raise SystemExit(f'Invalid VoodooHDA table header: {name}')
write(output / 'AppleALCPinConfigs.h', pin_header)
names = ['', 'External Speaker', 'Line Out', 'Internal Microphone', 'Line In', 'Headphones',
         'S/PDIF Out', 'Internal Speakers', 'External Microphone', 'S/PDIF In', 'HDMI', 'Digital Out']
pin_code = [header('AppleALCPinConfigs.cpp'), '#include "AppleALCPinConfigs.h"',
            'const char * const gALCPinNames[] = {' + ','.join(json.dumps(n) for n in names) + '};']
for typ, name, values in [('ALCPinConfig', 'gALCPinConfigs', pin_values), ('UInt32', 'gALCExtraVerbs', extra_verbs),
                          ('UInt32', 'gALCWakeVerbs', wake_verbs), ('ALCConfigEntry', 'gALCConfigEntries', pin_entries)]:
    encoded = [('{'+','.join(str(x) for x in v)+'}') if isinstance(v, list) else hex(v) for v in values]
    pin_code.append(f'const {typ} {name}[] = {{\n' + ',\n'.join(encoded) + '\n};')
lookup = (vendor / 'AppleALCPinConfigs.cpp').read_text().split('const ALCConfigEntry* alcLookupPinConfig', 1)[1]
pin_code.append('const ALCConfigEntry* alcLookupPinConfig' + lookup)
write(output / 'AppleALCPinConfigs.cpp', '\n'.join(pin_code))
write(output / 'Manifest.json', json.dumps({'commit': json.loads((root / 'VendorVersions.json').read_text())['VoodooHDA']['commit'],
      'pin_source_sha256': hashlib.sha256(pin_source.read_bytes()).hexdigest(), 'pin_entries': len(pin_entries),
      'pins': len(pin_values), 'extra_verbs': len(extra_verbs), 'wake_verbs': len(wake_verbs)}, sort_keys=True, indent=2) + '\n')

write(output / 'SHDAVoodooLog.hpp', header('SHDAVoodooLog.hpp') + '''#pragma once
#include <IOKit/IOLib.h>
#include <pexpert/pexpert.h>
#if DEBUG
#define SHDA_VD_DEBUG(...) do { int shdaDebug = 0; if (PE_parse_boot_argn("-shdadbg", &shdaDebug, sizeof(shdaDebug))) IOLog(__VA_ARGS__); } while (0)
#else
#define SHDA_VD_DEBUG(...) do {} while (0)
#endif
''')
info = plistlib.loads((vendor / 'Info-LE.plist').read_bytes())
info.update({'CFBundleExecutable': 'SimpleHDAVoodoo', 'CFBundleIdentifier': 'org.voodoo.driver.VoodooHDA',
             'CFBundleName': 'SimpleHDAVoodoo', 'CFBundleVersion': '3.7.1', 'CFBundleShortVersionString': '3.7.1',
             'OSBundleRequired': 'Root', 'LSMinimumSystemVersion': '10.15'})
personality = info['IOKitPersonalities']['VoodooHDA']
personality.pop('IONameMatch', None)
personality.update({'IOPCIClassMatch': '0x04010000&0xfffd0000', 'NodesToPatch': [], 'Boost': 0,
                    'DisableInputMonitor': True, 'IOProbeScore': 10000})
info['IOKitPersonalities'] = {'SimpleHDAVoodoo': personality}
write(output / 'Info.plist', plistlib.dumps(info))

objects = []
def uid(name): return hashlib.sha1(('Voodoo:' + name).encode()).hexdigest()[:24].upper()
def q(value): return json.dumps(str(value))
def obj(name, body):
    key = uid(name)
    objects.append(f'{key} = {{ {body} }};')
    return key
paths = ['Generated/Voodoo/' + name for name in units] + ['Backends/SHDAVoodooStart.cpp']
files, builds = [], []
for path in paths + ['Generated/Voodoo/Info.plist', 'Sources/SHDAVoodoo.hpp', 'Sources/SHDAOptions.hpp']:
    typ = 'sourcecode.c.c' if path.endswith('.c') else 'sourcecode.cpp.cpp' if path.endswith('.cpp') else 'text'
    ref = obj(path, f'isa = PBXFileReference; path = {q(path)}; sourceTree = "<group>"; lastKnownFileType = {q(typ)};')
    files.append(ref)
    if path in paths: builds.append(obj('build:' + path, f'isa = PBXBuildFile; fileRef = {ref};'))
product = obj('product', 'isa = PBXFileReference; explicitFileType = "wrapper.kext"; path = SimpleHDAVoodoo.kext; sourceTree = BUILT_PRODUCTS_DIR;')
group = obj('group', f'isa = PBXGroup; children = ({",".join(files + [product])},); sourceTree = "<group>";')
compile_phase = obj('compile', f'isa = PBXSourcesBuildPhase; buildActionMask = 2147483647; files = ({",".join(builds)},); runOnlyForDeploymentPostprocessing = 0;')
configs = []
for config in ('Debug', 'Release'):
    settings = {
        'ARCHS': 'x86_64', 'ONLY_ACTIVE_ARCH': 'NO', 'ALWAYS_SEARCH_USER_PATHS': 'NO', 'SDKROOT': 'macosx', 'SUPPORTED_PLATFORMS': 'macosx',
        'MACOSX_DEPLOYMENT_TARGET': '10.15', 'PRODUCT_NAME': 'SimpleHDAVoodoo',
        'PRODUCT_BUNDLE_IDENTIFIER': 'org.voodoo.driver.VoodooHDA', 'MODULE_NAME': 'org.voodoo.driver.VoodooHDA',
        'MODULE_VERSION': '3.7.1', 'MODULE_START': 'SimpleHDAVoodoo_start', 'MODULE_STOP': 'SimpleHDAVoodoo_stop',
        'INFOPLIST_FILE': 'Generated/Voodoo/Info.plist', 'CODE_SIGNING_ALLOWED': 'NO',
        'CLANG_CXX_LANGUAGE_STANDARD': 'c++17', 'CLANG_ENABLE_MODULES': 'NO',
        'GCC_ENABLE_CPP_EXCEPTIONS': 'NO', 'GCC_ENABLE_CPP_RTTI': 'NO', 'GCC_ENABLE_KERNEL_DEVELOPMENT': 'YES',
        'GCC_SYMBOLS_PRIVATE_EXTERN': 'YES', 'GCC_OPTIMIZATION_LEVEL': '0' if config == 'Debug' else '2',
        'KERNEL_EXTENSION_HEADER_SEARCH_PATHS': '$(SRCROOT)/Vendor/MacKernelSDK/Headers',
        'KERNEL_FRAMEWORK_HEADERS': '$(SRCROOT)/Vendor/MacKernelSDK/Headers',
        'HEADER_SEARCH_PATHS': ['$(SRCROOT)/Generated/Voodoo', '$(SRCROOT)/Sources', '$(SRCROOT)/Vendor/MacKernelSDK/Headers'],
        'LIBRARY_SEARCH_PATHS': ['$(SRCROOT)/Vendor/MacKernelSDK/Library/universal'],
        'GCC_PREPROCESSOR_DEFINITIONS': ['KERNEL=1', 'KERNEL_PRIVATE=1', 'SHDA_VOODOO_BACKEND=1', 'MULTICHANNEL=1', 'DP_AUDIO=1',
                                         'LINK_IOGRAPHICSFAMILY=1', 'DEBUG=' + ('1' if config == 'Debug' else '0')],
        'OTHER_CFLAGS': ['-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-mno-red-zone', '-msse4',
                         '-Wno-deprecated-declarations', '-Wno-format', '-Wno-unused-variable', '-Wno-multichar', '-Wno-inconsistent-missing-override'],
        'OTHER_LDFLAGS': ['-nostdlib', '-Wl,-no_fixup_chains', '-Wl,-undefined,dynamic_lookup', '-Wl,-headerpad,0x1000'],
        'STRIP_INSTALLED_PRODUCT': 'NO', 'COPY_PHASE_STRIP': 'NO',
        'CONFIGURATION_BUILD_DIR': '$(SRCROOT)/Build/Backends/$(CONFIGURATION)',
        'DEBUG_INFORMATION_FORMAT': 'dwarf-with-dsym', 'ENABLE_USER_SCRIPT_SANDBOXING': 'NO',
    }
    values = ''.join(k + ' = ' + ('(' + ','.join(q(x) for x in v) + ',)' if isinstance(v, list) else q(v)) + ';' for k, v in settings.items())
    configs.append(obj(config, f'isa = XCBuildConfiguration; name = {config}; buildSettings = {{{values}}};'))
config_list = obj('configs', f'isa = XCConfigurationList; buildConfigurations = ({",".join(configs)},); defaultConfigurationIsVisible = 0; defaultConfigurationName = Release;')
target = obj('target', f'isa = PBXNativeTarget; name = SimpleHDAVoodoo; productName = SimpleHDAVoodoo; productType = "com.apple.product-type.kernel-extension"; productReference = {product}; buildConfigurationList = {config_list}; buildPhases = ({compile_phase},); buildRules = (); dependencies = ();')
project = obj('project', f'isa = PBXProject; mainGroup = {group}; buildConfigurationList = {config_list}; compatibilityVersion = "Xcode 14.0"; developmentRegion = en; knownRegions = (en,); projectDirPath = ""; projectRoot = ""; targets = ({target},);')
write(root / 'SimpleHDAVoodoo.xcodeproj/project.pbxproj', '// !$*UTF8*$!\n' + header('project.pbxproj') + '{ archiveVersion = 1; classes = {}; objectVersion = 56; objects = {\n' + '\n'.join(objects) + f'\n}}; rootObject = {project}; }}\n')
write(root / 'SimpleHDAVoodoo.xcodeproj/project.xcworkspace/contents.xcworkspacedata', '<?xml version="1.0" encoding="UTF-8"?>\n<!--\n  contents.xcworkspacedata\n  SimpleHDA\n\n  Created by laobamac on 2026/12/6.\n  Copyright © 2026 laobamac. All rights reserved.\n-->\n<Workspace version="1.0"><FileRef location="self:"></FileRef></Workspace>\n')
if not args.prepare_only:
    log = root / 'Build' / f'xcode-voodoo-{args.configuration}.log'
    log.parent.mkdir(exist_ok=True)
    with log.open('w') as handle:
        result = subprocess.run(['xcodebuild', '-project', str(root / 'SimpleHDAVoodoo.xcodeproj'),
                                 '-target', 'SimpleHDAVoodoo', '-configuration', args.configuration,
                                 'build'], cwd=root, stdout=handle, stderr=subprocess.STDOUT)
    if result.returncode:
        print('\n'.join(log.read_text().splitlines()[-100:]))
        raise SystemExit('VoodooHDA backend build failed')
    print(f'Built embedded VoodooHDA backend: {args.configuration}')
