//
//  kern_start.cpp
//  SimpleHDA
//
//  Created by laobamac on 2026/8/10.
//  Copyright © 2026 laobamac. All rights reserved.
//
#include <Headers/kern_api.hpp>
#include <Headers/kern_patcher.hpp>
#include <Headers/plugin_start.hpp>
#include <IOKit/IORegistryEntry.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSUnserialize.h>
#include <libkern/OSKextLib.h>
#include <mach-o/nlist.h>
#include <mach/kmod.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
#include "SHDAMachO.hpp"
#include "SHDAPayload.hpp"
#include "SHDAResources.hpp"
#include "SHDAHAL.hpp"
#include "SHDAStart.hpp"
#include "SHDAKextLock.hpp"
#include "SHDALocalization.hpp"
#include "SHDAOptions.hpp"
#include "SHDAALC.hpp"
#include "SHDAAudio.hpp"
extern bool ADDPR(startSuccess);
extern "C" {
#include <libkern/kxld.h>
}

namespace {
KernelPatcher *runtimePatcher;
struct __attribute__((trivial_abi)) OwnedObject {
    OSObject *value;
    ~OwnedObject() { if (value) value->release(); }
    OwnedObject(const OwnedObject &) = delete;
    OwnedObject(OwnedObject &&other) : value(other.value) { other.value = nullptr; }
};
static_assert(sizeof(OwnedObject) == sizeof(void *), "OSSharedPtr ABI storage");
using Register = OwnedObject (*)(OSDictionary *, bool, int);
using Load = OSReturn (*)(const char *, bool, bool, uint8_t, uint8_t, void *);
using LoadObject = OSReturn (*)(OSObject *, uint8_t, uint8_t, void *);
using Identifier = const char *(*)(OSObject *);
using Loaded = bool (*)(const char *);
using Lookup = OwnedObject (*)(const char *);
using LookupAddress = OwnedObject (*)(uintptr_t);
using Flag = bool (*)(OSObject *);
using KCHeader = void *(*)(int);
using KCSlide = uintptr_t (*)(int);
using Allocate = kern_return_t (*)(vm_offset_t *, vm_size_t, boolean_t);
using Free = void (*)(vm_offset_t, vm_size_t);
Register registerImage;
Load loadImage;
LoadObject originalObjectLoad;
Identifier imageIdentifier;
Loaded isLoaded;
Lookup lookupImage;
LookupAddress lookupAddress;
Flag imageLoaded, imageStarted;
IORecursiveLock *kextLock;
OSObject *resident[8] {};
KCHeader kcHeader;
KCSlide kcSlide;
Allocate allocateImage;
Free freeImage;
OSReturn (*originalFileset)(OSDictionary *);
void (*originalCatalog)(bool);
thread_t filesetThread;
bool attempted;
bool startupReady;
bool stackClaimed;
char lastLinkError[1024];
const char *externalALCDrivers[] {"as.vit9696.AppleALC", "as.vit9696.AppleALCU"};
constexpr char voodooDriver[] = "org.voodoo.driver.VoodooHDA";
struct KextGuard {
    KextGuard() { IORecursiveLockLock(kextLock); }
    ~KextGuard() { IORecursiveLockUnlock(kextLock); }
};

constexpr auto GoldenGate = static_cast<KernelVersion>(27);
constexpr char legacyNVRAM[] = "com.apple.driver.AppleEFINVRAM";
constexpr char dspLibrary[] = "com.apple.driver.DspFuncLib";
constexpr char audioFamily[] = "com.apple.iokit.IOAudioFamily";
constexpr char mathLibrary[] = "com.apple.kec.Libm";
constexpr char vectorLibrary[] = "com.apple.vecLib.kext";

const char *nativeIDs[] {
    "com.apple.kernel", "com.apple.iokit.IOPCIFamily", legacyNVRAM,
    audioFamily, "com.apple.iokit.IOGraphicsFamily",
    "com.apple.iokit.IONDRVSupport"
};
const char *voodooIDs[] {
    "com.apple.kernel", "com.apple.iokit.IOPCIFamily", audioFamily, "com.apple.iokit.IOGraphicsFamily"
};
struct Dependency {
    const char *id {};
    shda::Buffer buffer;
};
Dependency dependencies[16];
size_t dependencyCount;
shda::Buffer kernelInterface;
void state(const char *value, const char *detail = "") {
    shda::publishState(value, detail);
}
void releaseDependencies() {
    for (size_t i = 0; i < dependencyCount; ++i) dependencies[i].buffer.clear();
    dependencyCount = 0;
    kernelInterface.clear();
}
bool liveRead(uint64_t address, void *destination, size_t length, void *) {
    if (address < 0xffffff0000000000ULL || length > 128U * 1024U * 1024U || address > UINT64_MAX - length) return false;
    memcpy(destination, reinterpret_cast<const void *>(address), length);
    return true;
}
const mach_header_64 *findNative(const char *id) {
    for (int kind = 1; kind <= 3; ++kind) {
        auto collection = static_cast<const mach_header_64 *>(kcHeader(kind));
        if (!collection) continue;
        auto image = shda::findEntry(collection, id);
        if (image) return image;
    }
    return nullptr;
}
bool ownsImage(OSObject *image) {
    if (!image) return false;
    for (auto own : resident) if (own == image) return true;
    return false;
}
bool isExternalALC(const char *id) {
    for (const auto candidate : externalALCDrivers) if (!strcmp(candidate, id)) return true;
    return false;
}
void selectALCProvider() {
    if (shda::bootFlag(PE_boot_args(), "-alcoff")) return;
    for (const auto id : externalALCDrivers) {
        auto image = lookupImage(id);
        if (image.value && imageLoaded(image.value) && imageStarted(image.value)) {
            shda::selectExternalALC(id);
            return;
        }
    }
}
void reportConflict(const char *id, bool blocked) {
    auto root = IORegistryEntry::getRegistryRoot();
    if (root) {
        root->setProperty("SimpleHDAConflictDriver", id);
        root->setProperty("SimpleHDAConflictAction", blocked ? "external-load-blocked" : "simplehda-disabled");
    }
    state(blocked ? "conflicting-audio-driver-blocked" : "conflicting-audio-driver", id);
}
bool rejectConflicts() {
    auto previous = lookupImage(voodooDriver);
    if (!ownsImage(previous.value) && (previous.value || isLoaded(voodooDriver) || findNative(voodooDriver))) {
        shda::disableAudio(nullptr);
        reportConflict(voodooDriver, false);
        return true;
    }
    return false;
}
OSReturn guardedLoad(OSObject *image, uint8_t start, uint8_t matching, void *personalities) {
    KextGuard guard;
    const bool own = ownsImage(image);
    if (own && !shda::audioEnabled()) return kOSKextReturnDisabled;
    const auto id = imageIdentifier(image);
    if (id && !own && (stackClaimed || shda::audioEnabled())) {
        if (isExternalALC(id)) {
            const auto provider = shda::externalALC();
            if (!shda::bootFlag(PE_boot_args(), "-alcoff") && (!provider || strcmp(id, provider))) {
                reportConflict(id, true);
                return kOSKextReturnDisabled;
            }
        } else if (!strcmp(id, voodooDriver)) {
            if (!stackClaimed) shda::disableAudio(nullptr);
            reportConflict(id, stackClaimed);
            if (stackClaimed) return kOSKextReturnDisabled;
        }
    }
    return originalObjectLoad(image, start, matching, personalities);
}
bool addDependency(const char *id, const mach_header_64 *header) {
    if (dependencyCount == 16 || !header) return false;
    auto &d = dependencies[dependencyCount];
    if (!shda::snapshot(header, liveRead, nullptr, d.buffer)) {
        IOLog("SimpleHDA: snapshot failed: %s\n", id);
        return false;
    }
    d.id = id;
    ++dependencyCount;
    IOLog("SimpleHDA: snapshot %s bytes=%lu\n", id, d.buffer.size);
    return true;
}
void readEQCalibration(void *instance) {
    auto options = IORegistryEntry::fromPath("IODeviceTree:/options");
    if (!options) return;
    auto property = options->copyProperty("EQCal");
    options->release();
    if (!property) return;
    auto data = OSDynamicCast(OSData, property);
    if (data && data->getLength() >= 8 && data->getLength() <= 0x200) {
        const auto bytes = static_cast<const uint8_t *>(data->getBytesNoCopy());
        uint16_t length;
        uint32_t expected;
        memcpy(&length, bytes + 2, sizeof(length));
        memcpy(&expected, bytes + 4, sizeof(expected));
        if (length >= 1 && length <= data->getLength()) {
            uint32_t crc = 0;
            for (size_t index = 0; index < length; ++index) {
                crc ^= index >= 4 && index < 8 ? 0 : bytes[index];
                for (unsigned bit = 0; bit < 8; ++bit)
                    crc = (crc >> 1) ^ ((crc & 1) ? 0x82f63b78U : 0U);
            }
            if (expected == 0x11222211 || expected == crc) {
                auto object = static_cast<uint8_t *>(instance);
                memcpy(object + 0xf2, bytes, data->getLength());
                object[0xf1] = 1;
            }
        }
    }
    property->release();
}
bool redirectCalibration(shda::Buffer &file) {
    constexpr char calibration[] = "__ZN20DspFuncCalibrationEQ22setParametersFromNVRamEv";
    constexpr char oldMetaClass[] = "__ZN13AppleEFINVRAM9metaClassE";
    constexpr char replacement[] = "__ZN9IOService9metaClassE";
    uint8_t jump[] {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
    static_assert(sizeof(replacement) <= sizeof(oldMetaClass), "replacement fits in string table");
    const auto header = reinterpret_cast<const mach_header_64 *>(file.data);
    auto command = reinterpret_cast<const uint8_t *>(header + 1);
    const symtab_command *symbols = nullptr;
    const section_64 *text = nullptr;
    for (uint32_t index = 0; index < header->ncmds; ++index) {
        auto load = reinterpret_cast<const load_command *>(command);
        if (load->cmd == LC_SYMTAB) symbols = reinterpret_cast<const symtab_command *>(load);
        if (load->cmd == LC_SEGMENT_64) {
            auto segment = reinterpret_cast<const segment_command_64 *>(load);
            auto section = reinterpret_cast<const section_64 *>(segment + 1);
            for (uint32_t j = 0; j < segment->nsects; ++j)
                if (!strncmp(section[j].sectname, "__text", 16)) text = section + j;
        }
        command += load->cmdsize;
    }
    if (!symbols || !text || text->size < sizeof(jump)) return false;
    auto nlist = reinterpret_cast<const nlist_64 *>(file.data + symbols->symoff);
    auto strings = reinterpret_cast<char *>(file.data + symbols->stroff);
    uint8_t *code = nullptr;
    char *oldSymbol = nullptr;
    for (uint32_t index = 0; index < symbols->nsyms; ++index) {
        auto name = strings + nlist[index].n_un.n_strx;
        auto value = nlist[index].n_value;
        if (!strcmp(name, calibration) && (nlist[index].n_type & N_TYPE) == N_SECT &&
            value >= text->addr && value - text->addr <= text->size - sizeof(jump))
            code = file.data + text->offset + value - text->addr;
        if (!strcmp(name, oldMetaClass) && nlist[index].n_type == (N_EXT | N_UNDF)) oldSymbol = name;
    }
    if (!code || !oldSymbol) return false;
    auto address = reinterpret_cast<uintptr_t>(readEQCalibration);
    memcpy(jump + 2, &address, sizeof(address));
    memcpy(code, jump, sizeof(jump));
    memcpy(oldSymbol, replacement, sizeof(replacement));
    return true;
}
bool redirectResources(shda::Buffer &buffer) {
    auto h = reinterpret_cast<mach_header_64 *>(buffer.data);
    auto p = reinterpret_cast<uint8_t *>(h + 1);
    unsigned found = 0;
    for (uint32_t i = 0; i < h->ncmds; ++i) {
        auto c = reinterpret_cast<load_command *>(p);
        if (c->cmd == LC_SYMTAB) {
            auto t = reinterpret_cast<symtab_command *>(c);
            auto n = reinterpret_cast<nlist_64 *>(buffer.data + t->symoff);
            auto strings = reinterpret_cast<const char *>(buffer.data + t->stroff);
            for (uint32_t j = 0; j < t->nsyms; ++j) {
                auto name = strings + n[j].n_un.n_strx;
                if (!strcmp(name, "_OSKextRequestResource")) { n[j].n_value = reinterpret_cast<uintptr_t>(shda::requestResource); ++found; }
                if (!strcmp(name, "__ZN15IORegistryEntry11setPropertyEPKcS1_")) n[j].n_value = reinterpret_cast<uintptr_t>(shda::setAudioProperty);
                if (!strcmp(name, "_OSKextCancelRequest")) { n[j].n_value = reinterpret_cast<uintptr_t>(shda::cancelResource); ++found; }
            }
        }
        p += c->cmdsize;
    }
    return found == 2;
}
struct Allocation {
    vm_offset_t address {};
    vm_size_t size {};
    shda::BranchStubs *branches {};
    ~Allocation() { if (branches) IOFree(branches, sizeof(*branches)); }
};
struct PendingImage {
    OSDictionary *plist {};
    vm_offset_t address {};
    vm_size_t size {};
};
bool existingStack() {
    for (size_t i = 0; i < shda::moduleCount; ++i) {
        if (shda::modules[i].backend != shda::selectedBackend() || shda::modules[i].nativeFallback) continue;
        auto previous = lookupImage(shda::modules[i].identifier);
        if (previous.value || isLoaded(shda::modules[i].identifier) || findNative(shda::modules[i].identifier)) {
            shda::disableAudio(nullptr);
            state("existing-stack", shda::modules[i].identifier);
            return true;
        }
    }
    return false;
}
bool registerStack(PendingImage *pending) {
    KextGuard guard;
    if (!shda::audioEnabled() || rejectConflicts() || existingStack()) return false;
    stackClaimed = true;
    for (size_t m = 0; m < shda::moduleCount; ++m) {
        auto &item = pending[m];
        if (!item.plist) continue;
        const auto id = shda::modules[m].identifier;
        state("registering", id);
        item.address = 0;
        auto registered = registerImage(item.plist, false, 0);
        if (!registered.value) { state("registration-failed", id); return false; }
        resident[m] = registered.value;
        registered.value = nullptr;
        IOLog("SimpleHDA: registered and retained %s; IOKit will load it on matching\n", id);
    }
    return true;
}
Allocation *branchAllocation;
kxld_addr_t allocate(size_t size, KXLDAllocateFlags *flags, void *context) {
    auto a = static_cast<Allocation *>(context);
    if (!size || size > 32U * 1024U * 1024U || a->address || a->size) return 0;
    a->size = (size + 4095) & ~vm_size_t(4095);
    if (branchAllocation == a) {
        a->branches = static_cast<shda::BranchStubs *>(IOMalloc(sizeof(shda::BranchStubs)));
        if (!a->branches) return 0;
        memset(a->branches, 0, sizeof(*a->branches));
        a->branches->offset = a->size;
        a->size += shda::BranchStubs::PageSize;
    }
    if (allocateImage(&a->address, a->size, false) != KERN_SUCCESS) { a->address = 0; return 0; }
    *flags = kKxldAllocateWritable;
    return a->address;
}
void logLink(KXLDLogSubsystem, KXLDLogLevel level, const char *format, va_list args, void *) {
    if (level > kKxldLogBasic && !ADDPR(debugEnabled)) return;
    char text[1024];
    vsnprintf(text, sizeof(text), format, args);
    if (level == kKxldLogErr) {
        strlcpy(lastLinkError, text, sizeof(lastLinkError));
        auto root = IORegistryEntry::getRegistryRoot();
        if (root) root->setProperty("SimpleHDALinkError", text);
    }
    IOLog("SimpleHDA: %s\n", text);
}
bool setNumber(OSDictionary *dict, const char *key, uint64_t value) {
    auto n = OSNumber::withNumber(value, 64);
    if (!n) return false;
    auto result = dict->setObject(key, n);
    n->release();
    return result;
}
void *retainCallbackOwner(uintptr_t callback) {
    auto owner = lookupAddress(callback);
    auto value = owner.value;
    owner.value = nullptr;
    return value;
}
bool canDeliver(void *owner) {
    auto object = static_cast<OSObject *>(owner);
    return imageLoaded(object) && imageStarted(object);
}
void releaseCallbackOwner(void *owner) { static_cast<OSObject *>(owner)->release(); }
size_t instructionLength(const uint8_t *code) { return Disassembler::quickInstructionSize(reinterpret_cast<uintptr_t>(code), 1); }
bool kernelDataAddress(uintptr_t address, size_t length) {
    auto header = findNative("com.apple.kernel");
    if (!header) return false;
    auto command = reinterpret_cast<const uint8_t *>(header + 1);
    for (uint32_t i = 0; i < header->ncmds; ++i) {
        auto c = reinterpret_cast<const load_command *>(command);
        if (c->cmd == LC_SEGMENT_64) {
            auto segment = reinterpret_cast<const segment_command_64 *>(c);
            if ((segment->initprot & VM_PROT_WRITE) && address >= segment->vmaddr &&
                address - segment->vmaddr <= segment->vmsize && length <= segment->vmsize - (address - segment->vmaddr)) return true;
        }
        command += c->cmdsize;
    }
    return false;
}
bool addNative(const char *id, const mach_header_64 *header, bool load = true) {
    if (load) {
        state("native-loading", id);
        auto result = loadImage(id, false, true, 0, 2, nullptr);
        if (result != kOSReturnSuccess) {
            IOLog("SimpleHDA: native load %s error=0x%x\n", id, result);
            state("native-load-failed", id);
            return false;
        }
    }
    state("native-snapshot", id);
    if (addDependency(id, header)) return true;
    state("native-snapshot-failed", id);
    return false;
}
bool run() {
    {
        KextGuard guard;
        if (!shda::audioEnabled() || rejectConflicts() || existingStack()) return false;
    }
    const bool voodoo = shda::selectedBackend() == shda::Backend::Voodoo;
    if (shda::moduleCount > sizeof(resident) / sizeof(resident[0])) { state("payload-limit-exceeded"); return false; }
    if (!shda::prepareExternalALCLayout()) { state("external-alc-layout-failed"); return false; }
    shda::configureLocalization();
    if (!voodoo && !shda::initializeResources({kextLock, retainCallbackOwner, canDeliver, releaseCallbackOwner})) { state("resource-init-failed"); return false; }
    const bool redirectLegacyNVRAM = !voodoo && !findNative(legacyNVRAM);
    shda::Buffer *localizationSource = nullptr;
    const auto ids = voodoo ? voodooIDs : nativeIDs;
    const size_t idCount = voodoo ? sizeof(voodooIDs) / sizeof(voodooIDs[0]) : sizeof(nativeIDs) / sizeof(nativeIDs[0]);
    for (size_t i = 0; i < idCount; ++i) {
        if (redirectLegacyNVRAM && !strcmp(ids[i], legacyNVRAM)) continue;
        if (!addNative(ids[i], findNative(ids[i]), i != 0)) return false;
        if (!strcmp(ids[i], audioFamily)) localizationSource = &dependencies[dependencyCount - 1].buffer;
    }
    if (!localizationSource) { state("localization-source-missing"); return false; }
    {
        auto &buffer = *localizationSource;
        auto header = reinterpret_cast<mach_header_64 *>(buffer.data);
        auto command = reinterpret_cast<uint8_t *>(header + 1);
        unsigned bindings = 0;
        for (uint32_t i = 0; i < header->ncmds; ++i) {
            auto c = reinterpret_cast<load_command *>(command);
            if (c->cmd == LC_SYMTAB) {
                auto t = reinterpret_cast<symtab_command *>(c);
                auto symbols = reinterpret_cast<nlist_64 *>(buffer.data + t->symoff);
                auto names = reinterpret_cast<const char *>(buffer.data + t->stroff);
                for (uint32_t j = 0; j < t->nsyms; ++j)
                    bindings += shda::bindLocalizationSymbol(names + symbols[j].n_un.n_strx, symbols[j].n_value);
            }
            command += c->cmdsize;
        }
        if (bindings != shda::localizationImportCount) { state("localization-symbols-missing"); return false; }
        if (!runtimePatcher || !shda::routeSelectorLocalization(*runtimePatcher)) {
            state("selector-localization-hook-failed"); return false;
        }
    }
    if (!shda::interfaceFor(dependencies[0].buffer, kernelInterface)) { state("kernel-interface-failed"); return false; }
    if (!redirectResources(dependencies[0].buffer)) { state("resource-symbols-missing"); return false; }
    KXLDContext *linker = nullptr;
    if (kxld_create_context(&linker, allocate, logLink, kKxldFlagDefault, CPU_TYPE_X86_64,
        CPU_SUBTYPE_X86_64_ALL, 4096) != KERN_SUCCESS) { state("linker-init-failed"); return false; }
    bool success = true;
    PendingImage pending[8] {};
    for (size_t m = 0; m < shda::moduleCount; ++m) {
        auto &module = shda::modules[m];
        if (module.backend != shda::selectedBackend()) continue;
        if (module.nativeFallback) {
            if (auto native = findNative(module.identifier)) {
                if (!addNative(module.identifier, native)) { success = false; break; }
                continue;
            }
            auto previous = lookupImage(module.identifier);
            if (previous.value || isLoaded(module.identifier)) {
                state("native-snapshot-failed", module.identifier);
                success = false;
                break;
            }
            if (!strcmp(module.identifier, vectorLibrary) && !addNative(mathLibrary, findNative(mathLibrary))) {
                success = false;
                break;
            }
        }
        state("linking", module.identifier);
        shda::Buffer file {static_cast<uint8_t *>(IOMalloc(module.executableSize)), module.executableSize};
        if (!file.data) { state("out-of-memory"); success = false; break; }
        memcpy(file.data, module.executable, file.size);
        const bool redirectNVRAM = redirectLegacyNVRAM && !strcmp(module.identifier, dspLibrary);
        if (redirectNVRAM && (!shda::validateFile(file.data, file.size) || !redirectCalibration(file))) {
            file.clear();
            state("calibration-layout-unsupported", module.identifier);
            success = false;
            break;
        }
        KXLDDependency deps[16] {};
        for (size_t i = 0; i < dependencyCount; ++i) {
            deps[i].kext = dependencies[i].buffer.data;
            deps[i].kext_size = dependencies[i].buffer.size;
            deps[i].kext_name = const_cast<char *>(dependencies[i].id);
            deps[i].is_direct_dependency = i == 0;
            for (size_t j = 0; j < module.libraryCount; ++j)
                if (!strcmp(module.libraries[j], dependencies[i].id)) deps[i].is_direct_dependency = true;
        }
        deps[0].interface = kernelInterface.data;
        deps[0].interface_size = kernelInterface.size;
        deps[0].interface_name = const_cast<char *>("SimpleHDA.kernel-interface");
        Allocation allocation;
        lastLinkError[0] = 0;
        u_char *linked = nullptr;
        kxld_addr_t kmod = 0;
        branchAllocation = &allocation;
        auto result = shda::validateFile(file.data, file.size) ?
            kxld_link_file(linker, file.data, file.size, module.identifier, &allocation,
                deps, static_cast<unsigned>(dependencyCount), &linked, &kmod) : KERN_INVALID_ARGUMENT;
        branchAllocation = nullptr;
        file.clear();
        if (result != KERN_SUCCESS || !allocation.address || reinterpret_cast<uintptr_t>(linked) != allocation.address ||
            kmod < allocation.address || kmod > allocation.address + allocation.size - sizeof(kmod_info_t)) {
            if (allocation.address) freeImage(allocation.address, allocation.size);
            IOLog("SimpleHDA: link error %s result=0x%x\n", module.identifier, result);
            char detail[512];
            snprintf(detail, sizeof(detail), "%s result=0x%x %s", module.identifier, result, lastLinkError);
            state("link-failed", detail); success = false; break;
        }
        if (!allocation.branches || !allocation.branches->emit(linked, allocation.size, allocation.address)) {
            freeImage(allocation.address, allocation.size);
            state("branch-stubs-failed", module.identifier);
            success = false;
            break;
        }
        auto image = reinterpret_cast<mach_header_64 *>(allocation.address);
        if (!addDependency(module.identifier, image)) {
            freeImage(allocation.address, allocation.size);
            state("linked-snapshot-failed", module.identifier); success = false; break;
        }
        auto plist = OSDynamicCast(OSDictionary, OSUnserializeXML(module.plist));
        if (redirectNVRAM && plist) {
            const char *libraryKeys[] {"OSBundleLibraries", "OSBundleLibraries_x86_64"};
            for (const auto key : libraryKeys) {
                auto libraries = OSDynamicCast(OSDictionary, plist->getObject(key));
                if (libraries) libraries->removeObject(legacyNVRAM);
            }
        }
        auto slide = kcSlide(0);
        auto info = reinterpret_cast<kmod_info_t *>(kmod);
        if (!plist || !shda::preparePrelink(linked, allocation.size, slide) ||
            !setNumber(plist, "_PrelinkExecutableLoadAddr", allocation.address - slide) ||
            !setNumber(plist, "_PrelinkExecutableSize", allocation.size) ||
            !setNumber(plist, "_PrelinkKmodInfo", kmod - slide)) {
            if (plist) plist->release();
            freeImage(allocation.address, allocation.size);
            state("prelink-preparation-failed", module.identifier); success = false; break;
        }
        if (allocation.branches->count) info->size = allocation.size;
        info->address -= slide;
        pending[m] = {plist, allocation.address, allocation.size};
    }
    kxld_destroy_context(linker);
    if (success) success = registerStack(pending);
    for (auto &item : pending) {
        if (item.plist) item.plist->release();
        if (item.address) freeImage(item.address, item.size);
    }
    if (success) state("stack-registered");
    return success;
}
void catalog(bool matching) {
    if (!attempted && __atomic_load_n(&filesetThread, __ATOMIC_ACQUIRE) == current_thread() && kcHeader(2)) {
        attempted = true;
        if (shda::audioEnabled()) state("system-kc-ready");
        if (!run()) shda::disableAudio(nullptr);
        releaseDependencies();
    }
    originalCatalog(matching);
}
OSReturn fileset(OSDictionary *request) {
    auto owner = current_thread();
    thread_t empty = nullptr;
    if (!__atomic_compare_exchange_n(&filesetThread, &empty, owner, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
        return originalFileset(request);
    auto result = originalFileset(request);
    __atomic_store_n(&filesetThread, nullptr, __ATOMIC_RELEASE);
    if (!attempted) state("system-kc-hook-not-reached");
    return result;
}
void patcherReady(void *, KernelPatcher &patcher) {
    if (!startupReady) return;
    runtimePatcher = &patcher;
    state("patcher-ready");
    const char *symbols[] {
        "__ZN6OSKext21withPrelinkedInfoDictEP12OSDictionaryb7kc_kind",
        "__ZN6OSKext22loadKextWithIdentifierEPKcbbhhP7OSArray",
        "__ZN6OSKext26isKextWithIdentifierLoadedEPKc",
        "_PE_get_kc_header", "_PE_get_kc_slide", "_kext_alloc", "_kext_free",
        "__ZN6OSKext24lookupKextWithIdentifierEPKc",
        "__ZN6OSKext13cancelRequestEjPPv",
        "__ZN6OSKext21lookupKextWithAddressEm",
        "__ZN6OSKext8isLoadedEv",
        "__ZN6OSKext9isStartedEv",
        "__ZN6OSKext20getIdentifierCStringEv"
    };
    constexpr size_t symbolCount = sizeof(symbols) / sizeof(symbols[0]);
    mach_vm_address_t addresses[symbolCount] {};
    for (size_t i = 0; i < symbolCount; ++i) {
        addresses[i] = patcher.solveSymbol(KernelPatcher::KernelID, symbols[i]);
        if (!addresses[i]) { patcher.clearError(); state("kernel-symbol-missing", symbols[i]); return; }
    }
    registerImage = reinterpret_cast<Register>(addresses[0]);
    loadImage = reinterpret_cast<Load>(addresses[1]);
    isLoaded = reinterpret_cast<Loaded>(addresses[2]);
    kcHeader = reinterpret_cast<KCHeader>(addresses[3]);
    kcSlide = reinterpret_cast<KCSlide>(addresses[4]);
    allocateImage = reinterpret_cast<Allocate>(addresses[5]);
    freeImage = reinterpret_cast<Free>(addresses[6]);
    lookupImage = reinterpret_cast<Lookup>(addresses[7]);
    lookupAddress = reinterpret_cast<LookupAddress>(addresses[9]);
    imageLoaded = reinterpret_cast<Flag>(addresses[10]);
    imageStarted = reinterpret_cast<Flag>(addresses[11]);
    imageIdentifier = reinterpret_cast<Identifier>(addresses[12]);
    auto slot = shda::kextLockSlot(reinterpret_cast<const uint8_t *>(addresses[7]), addresses[7],
        reinterpret_cast<const uint8_t *>(addresses[8]), addresses[8], instructionLength);
    if (!slot || !kernelDataAddress(slot, sizeof(kextLock))) { releaseDependencies(); state("native-kext-lock-unverified"); return; }
    memcpy(&kextLock, reinterpret_cast<const void *>(slot), sizeof(kextLock));
    if (reinterpret_cast<uintptr_t>(kextLock) < 0xffffff0000000000ULL) { releaseDependencies(); state("native-kext-lock-missing"); return; }
    KextGuard guard;
    selectALCProvider();
    if (rejectConflicts()) return;
    const bool voodoo = shda::selectedBackend() == shda::Backend::Voodoo;
    if (!voodoo) {
        shda::configureHAL();
    } else if (auto root = IORegistryEntry::getRegistryRoot()) root->setProperty("SimpleHDAHALMode", "not-applicable");
    KernelPatcher::RouteRequest requests[] {
        {"__ZN6OSKext4loadEhhP7OSArray", guardedLoad, originalObjectLoad},
        {"__ZN6OSKext33sendAllKextPersonalitiesToCatalogEb", catalog, originalCatalog},
        {"__ZN6OSKext16loadFileSetKextsEP12OSDictionary", fileset, originalFileset}
    };
    if (!patcher.routeMultiple(KernelPatcher::KernelID, requests)) {
        releaseDependencies();
        patcher.clearError(); state("kernel-hook-failed"); return;
    }
    if (!shda::monitorAudioEngines()) { state("audio-engine-monitor-failed"); return; }
    shda::enableAudio();
    state("waiting-system-kc");
}
void start() {
    shda::initializeOptions();
    auto error = lilu.onPatcherLoad(patcherReady);
    if (error != LiluAPI::Error::NoError) {
        ADDPR(startSuccess) = false;
        state("lilu-callback-registration-failed");
        return;
    }
    if (!shda::initializeAudioCallbacks() || !shda::initializeALC()) { state("audio-callback-registration-failed"); return; }
    startupReady = true;
    state("waiting-lilu-patcher");
}
const char *disable[] {"-shdaoff"};
const char *debug[] {"-shdadbg"};
}
extern "C" uint64_t shda_branch_stub(uint64_t target) {
    return branchAllocation && branchAllocation->branches ? branchAllocation->branches->resolve(branchAllocation->address, target) : 0;
}
void shda::publishState(const char *value, const char *detail) {
    IOLog("SimpleHDA: state=%s detail=%s\n", value, detail);
    auto root = IORegistryEntry::getRegistryRoot();
    if (root) {
        root->setProperty("SimpleHDAVersion", xStringify(MODULE_VERSION));
        root->setProperty("SimpleHDAState", value);
        root->setProperty("SimpleHDADetail", detail);
    }
}
PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME), parseModuleVersion(xStringify(MODULE_VERSION)), LiluAPI::AllowNormal,
    disable, 1, debug, 1, nullptr, 0,
    KernelVersion::Tahoe, GoldenGate, start
};
