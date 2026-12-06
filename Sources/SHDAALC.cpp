//
//  SHDAALC.cpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#include "SHDAALC.hpp"
#include "SHDAOptions.hpp"
#include "SHDAStart.hpp"
#include "kern_alc.hpp"
#include <Headers/kern_api.hpp>
#include <Headers/kern_devinfo.hpp>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSUnserialize.h>

namespace {
OSDictionary *configuration;
uint32_t patchFailures;
constexpr uint32_t payloadKernel = 24;
bool compatible(uint32_t version, uint32_t min, uint32_t max) {
    return (!min || version >= min) && (!max || version <= max);
}
}
namespace shda {
bool initializeALC() {
    if (selectedBackend() != Backend::Native) return true;
    auto object = OSUnserializeXML(alcPinConfiguration);
    configuration = OSDynamicCast(OSDictionary, object);
    if (!configuration || !OSDynamicCast(OSArray, configuration->getObject("HDAConfigDefault"))) {
        if (object) object->release();
        configuration = nullptr;
        return false;
    }
    AlcEnabler::createShared();
    return AlcEnabler::getShared()->init();
}
OSDictionary *alcConfiguration() { return configuration; }
bool prepareExternalALCLayout() {
    if (!externalALC()) return true;
    auto info = DeviceInfo::create();
    if (!info) return false;
    auto analog = info->audioBuiltinAnalog;
    if (analog && !analog->getProperty("no-controller-inject")) {
        normalizeLayoutProperty(analog, "layout-id");
        normalizeLayoutProperty(analog, "alc-layout-id");
        uint32_t layout;
        if (layoutOverride(layout)) {
            analog->setProperty("alc-layout-id", &layout, sizeof(layout));
            recordLayout(analog, layout, "boot-argument");
        } else if (readLayoutProperty(analog, "alc-layout-id", layout)) {
            recordLayout(analog, layout, "alc-layout-id");
        }
        analog->setProperty("SimpleHDABackend", "native");
    }
    if (info->audioBuiltinDigital) info->audioBuiltinDigital->setProperty("SimpleHDABackend", "native");
    for (size_t i = 0; i < info->videoExternal.size(); ++i)
        if (info->videoExternal[i].audio) info->videoExternal[i].audio->setProperty("SimpleHDABackend", "native");
    DeviceInfo::deleter(info);
    return true;
}
bool compatibleALCResource(uint32_t min, uint32_t max) { return compatible(payloadKernel, min, max); }
bool compatibleALCPatch(const KextPatch &patch) {
    const auto id = patch.patch.kext->id;
    const bool payload = !strcmp(id, "com.apple.driver.AppleHDA") ||
        !strcmp(id, "com.apple.driver.AppleHDAController") || !strcmp(id, "com.apple.iokit.IOHDAFamily");
    return compatible(payload ? payloadKernel : static_cast<uint32_t>(getKernelVersion()), patch.minKernel, patch.maxKernel);
}
void applyALCPatch(KernelPatcher &patcher, const KextPatch &patch) {
    patcher.applyLookupPatch(&patch.patch);
    if (patcher.getError() != KernelPatcher::Error::NoError) {
        IOLog("SimpleHDA: ALC patch failed target=%s error=%d length=%lu count=%lu\n", patch.patch.kext->id,
            static_cast<int>(patcher.getError()), patch.patch.size, patch.patch.count);
        auto root = IORegistryEntry::getRegistryRoot();
        if (root) root->setProperty("SimpleHDAALCPatchFailures", ++patchFailures, 32);
    }
}
bool validateALCLayout(IORegistryEntry *entry, const CodecModInfo *info, uint32_t layout, uint32_t codec, uint32_t revision) {
    bool hasLayout = info->layoutNum == 0;
    bool hasPlatform = info->platformNum == 0;
    for (size_t i = 0; i < info->layoutNum; ++i)
        if (info->layouts[i].layout == layout && compatibleALCResource(info->layouts[i].minKernel, info->layouts[i].maxKernel)) hasLayout = true;
    for (size_t i = 0; i < info->platformNum; ++i)
        if (info->platforms[i].layout == layout && compatibleALCResource(info->platforms[i].minKernel, info->platforms[i].maxKernel)) hasPlatform = true;
    if (entry) {
        entry->setProperty("SimpleHDACodecID", codec, 32);
        entry->setProperty("SimpleHDACodecRevision", revision, 32);
        entry->setProperty("SimpleHDALayoutSupported", hasLayout && hasPlatform);
    }
    if (!hasLayout || !hasPlatform) {
        char detail[160];
        snprintf(detail, sizeof(detail), "codec=%08x revision=%08x layout=%u layout-file=%d platform-file=%d", codec, revision, layout, hasLayout, hasPlatform);
        publishState("unsupported-layout", detail);
    }
    return hasLayout && hasPlatform;
}
void recordALCResource(IORegistryEntry *entry, bool layout, uint32_t selected) {
    if (entry) entry->setProperty(layout ? "SimpleHDALayoutApplied" : "SimpleHDAPlatformApplied", selected, 32);
}
bool belongsToController(IORegistryEntry *entry, IORegistryEntry *controller) {
    if (!controller) return false;
    for (unsigned depth = 0; entry && depth < 64; ++depth, entry = entry->getParentEntry(gIOServicePlane))
        if (entry == controller) return true;
    return false;
}
}
