//
//  SHDAOptions.cpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#include "SHDAOptions.hpp"
#include "SHDAStart.hpp"
#include <IOKit/IOLib.h>
#include <IOKit/IORegistryEntry.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSNumber.h>
#include <pexpert/pexpert.h>

namespace {
shda::Backend backend;
shda::LayoutArgument selectedLayout;
const char *layoutSource;
bool enabled;
const char *externalProvider;
}
namespace shda {
void initializeOptions() {
    auto args = PE_boot_args();
    backend = bootFlag(args, "-shdavd") ? Backend::Voodoo : Backend::Native;
    selectedLayout = selectBootLayout(args, layoutSource);
    const char *keys[] {"shdaid", "alcid"};
    for (const auto key : keys) {
        auto value = bootLayout(args, key);
        if (value.present && !value.valid) IOLog("SimpleHDA: ignored invalid %s\n", key);
    }
    auto root = IORegistryEntry::getRegistryRoot();
    if (root) {
        root->setProperty("SimpleHDABackend", backend == Backend::Voodoo ? "voodoo" : "native");
        root->setProperty("SimpleHDABackendRequested", backend == Backend::Voodoo ? "voodoo" : "native");
        root->setProperty("SimpleHDAALCProvider", backend == Backend::Voodoo ? "not-applicable" : "embedded");
        root->setProperty("SimpleHDAAudioEnabled", false);
    }
    if (selectedLayout.valid) recordLayout(root, selectedLayout.value, layoutSource);
}
Backend selectedBackend() {
    Backend value;
    __atomic_load(&backend, &value, __ATOMIC_ACQUIRE);
    return value;
}
void selectExternalALC(const char *id) {
    __atomic_store_n(&externalProvider, id, __ATOMIC_RELEASE);
    Backend native = Backend::Native;
    __atomic_store(&backend, &native, __ATOMIC_RELEASE);
    auto root = IORegistryEntry::getRegistryRoot();
    if (root) {
        root->setProperty("SimpleHDABackend", "native");
        root->setProperty("SimpleHDAALCProvider", id);
        root->setProperty("SimpleHDACoexistence", "external-alc");
    }
    IOLog("SimpleHDA: restoring AppleHDA with external provider %s\n", id);
}
const char *externalALC() { return __atomic_load_n(&externalProvider, __ATOMIC_ACQUIRE); }
bool embeddedALCEnabled() { return audioEnabled() && selectedBackend() == Backend::Native && !externalALC(); }
bool layoutOverride(uint32_t &value) {
    if (!selectedLayout.valid) return false;
    value = selectedLayout.value;
    return true;
}
bool readLayoutProperty(IORegistryEntry *entry, const char *key, uint32_t &value) {
    if (!entry) return false;
    auto property = entry->copyProperty(key);
    bool valid = false;
    if (auto data = OSDynamicCast(OSData, property)) {
        if (data->getLength() == sizeof(value)) { memcpy(&value, data->getBytesNoCopy(), sizeof(value)); valid = true; }
    } else if (auto number = OSDynamicCast(OSNumber, property)) {
        if (number->unsigned64BitValue() <= UINT32_MAX) { value = number->unsigned32BitValue(); valid = true; }
    }
    if (property) property->release();
    return valid;
}
void normalizeLayoutProperty(IORegistryEntry *entry, const char *key) {
    uint32_t value;
    if (readLayoutProperty(entry, key, value)) entry->setProperty(key, &value, sizeof(value));
}
void recordLayout(IORegistryEntry *entry, uint32_t value, const char *source) {
    if (!entry) return;
    if (entry != IORegistryEntry::getRegistryRoot()) entry->setProperty("SimpleHDABackend", "native");
    entry->setProperty("SimpleHDALayoutID", value, 32);
    entry->setProperty("SimpleHDALayoutSource", selectedLayout.valid ? layoutSource : source);
    IOLog("SimpleHDA: %s layout=%u source=%s\n", entry->getName(), value, selectedLayout.valid ? layoutSource : source);
}
bool audioEnabled() { return __atomic_load_n(&enabled, __ATOMIC_ACQUIRE); }
void enableAudio() {
    __atomic_store_n(&enabled, true, __ATOMIC_RELEASE);
    auto root = IORegistryEntry::getRegistryRoot();
    if (root) root->setProperty("SimpleHDAAudioEnabled", true);
}
void disableAudio(const char *reason) {
    __atomic_store_n(&enabled, false, __ATOMIC_RELEASE);
    auto root = IORegistryEntry::getRegistryRoot();
    if (root) root->setProperty("SimpleHDAAudioEnabled", false);
    if (reason) publishState("audio-disabled", reason);
}
}
