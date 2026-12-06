//
//  SHDAVoodoo.hpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#pragma once
#include "SHDAOptions.hpp"
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSIterator.h>
#include <libkern/c++/OSBoolean.h>
#include <pexpert/pexpert.h>
#if SHDA_VOODOO_BACKEND
#include "Tables.h"
#endif

namespace shda {
inline bool isHDAController(IOService *provider) {
    auto pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci || pci->getProperty("no-controller-inject")) return false;
    const auto code = pci->configRead32(kIOPCIConfigRevisionID) >> 8;
    return (code & 0xffff00U) == 0x040300U;
}
inline bool voodooEnabled() {
    const char *args = PE_boot_args();
    if (!bootFlag(args, "-shdavd") || bootFlag(args, "-shdaoff")) return false;
    auto root = IORegistryEntry::getRegistryRoot();
    if (!root) return false;
    auto enabled = root->copyProperty("SimpleHDAAudioEnabled");
    const bool active = enabled == kOSBooleanTrue;
    if (enabled) enabled->release();
    return active;
}
inline bool voodooAllowed(IOService *provider, IOService *self) {
    if (!voodooEnabled()) return false;
    bool hda = isHDAController(provider);
#if SHDA_VOODOO_BACKEND
    if (!hda) {
        auto pci = OSDynamicCast(IOPCIDevice, provider);
        if (!pci || pci->getProperty("no-controller-inject") || (pci->configRead32(kIOPCIConfigRevisionID) >> 16) != 0x0401) return false;
        const auto id = pci->configRead32(kIOPCIConfigVendorID);
        for (unsigned i = 0; gControllerList[i].name; ++i)
            if (gControllerList[i].model == id) { hda = true; break; }
    }
#endif
    if (!hda) return false;
    if (provider->isOpen() && !provider->isOpen(self)) {
        provider->setProperty("SimpleHDAControllerConflict", "provider-already-open");
        return false;
    }
    auto clients = provider->getClientIterator();
    if (!clients) return false;
    bool available = true;
    while (auto object = clients->getNextObject()) {
        if (object == self) continue;
        if (object->metaCast("AppleGFXHDAController") || object->metaCast("AppleHDAController") || object->metaCast("VoodooHDADevice")) {
            provider->setProperty("SimpleHDAControllerConflict", object->getMetaClass()->getClassName());
            IOLog("SimpleHDA: controller %s is already owned by %s\n", provider->getName(), object->getMetaClass()->getClassName());
            available = false;
            break;
        }
    }
    clients->release();
    return available;
}
inline bool voodooProperty(IORegistryEntry *entry, const char *key, uint32_t &value) {
    auto object = entry->copyProperty(key);
    bool valid = false;
    if (auto data = OSDynamicCast(OSData, object)) {
        if (data->getLength() == sizeof(value)) { memcpy(&value, data->getBytesNoCopy(), sizeof(value)); valid = true; }
    } else if (auto number = OSDynamicCast(OSNumber, object)) {
        if (number->unsigned64BitValue() <= UINT32_MAX) { value = number->unsigned32BitValue(); valid = true; }
    }
    if (object) object->release();
    return valid;
}
inline uint32_t voodooLayout(IORegistryEntry *entry) {
    const char *source;
    auto boot = selectBootLayout(PE_boot_args(), source);
    uint32_t value = boot.value;
    if (!boot.valid) {
        if (voodooProperty(entry, "alc-layout-id", value)) source = "alc-layout-id";
        else if (voodooProperty(entry, "layout-id", value)) source = "layout-id";
        else { source = "automatic"; value = 0; }
    }
    entry->setProperty("SimpleHDABackend", "voodoo");
    entry->setProperty("SimpleHDALayoutID", value, 32);
    entry->setProperty("SimpleHDALayoutSource", source);
    IOLog("SimpleHDA: voodoo controller=%s layout=%u source=%s\n", entry->getName(), value, source);
    return value;
}
}
