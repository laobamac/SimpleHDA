//
//  SHDAAudio.cpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#include "SHDAAudio.hpp"
#include "SHDAOptions.hpp"
#include "SHDAStart.hpp"
#include "SHDAVoodoo.hpp"
#include <Headers/kern_api.hpp>

namespace {
const char *gfxPaths[] {"/System/Library/Extensions/AppleGFXHDA.kext/Contents/MacOS/AppleGFXHDA"};
KernelPatcher::KextInfo gfx {"com.apple.driver.AppleGFXHDA", gfxPaths, 1, {true}, {}, 0};
mach_vm_address_t originalGfxProbe;
IONotifier *engineNotifier;
uint32_t publishedEngines;
IOService *gfxProbe(IOService *service, IOService *provider, SInt32 *score) {
    if (shda::audioEnabled() && shda::selectedBackend() == shda::Backend::Voodoo && shda::isHDAController(provider)) return nullptr;
    return FunctionCast(gfxProbe, originalGfxProbe)(service, provider, score);
}
bool enginePublished(void *, void *, IOService *engine, IONotifier *) {
    if (!shda::audioEnabled()) return true;
    auto entry = static_cast<IORegistryEntry *>(engine);
    for (unsigned depth = 0; entry && depth < 64; ++depth, entry = entry->getParentEntry(gIOServicePlane)) {
        if (entry == IORegistryEntry::getRegistryRoot()) break;
        if (!entry->getProperty("SimpleHDABackend")) continue;
        engine->setProperty("SimpleHDAAudioEngine", true);
        auto root = IORegistryEntry::getRegistryRoot();
        if (root) root->setProperty("SimpleHDAEnginesPublished", __atomic_add_fetch(&publishedEngines, 1U, __ATOMIC_RELAXED), 32);
        shda::publishState("audio-engine-published", engine->getName());
        break;
    }
    return true;
}
}
namespace shda {
bool initializeAudioCallbacks() {
    if (selectedBackend() != Backend::Voodoo) return true;
    return lilu.onKextLoad(&gfx, 1, [](void *, KernelPatcher &patcher, size_t index, mach_vm_address_t address, size_t size) {
        if (!audioEnabled() || selectedBackend() != Backend::Voodoo || index != gfx.loadIndex) return;
        KernelPatcher::RouteRequest route {"__ZN21AppleGFXHDAController5probeEP9IOServicePi", gfxProbe, originalGfxProbe};
        if (!patcher.routeMultiple(index, &route, 1, address, size)) {
            patcher.clearError();
            disableAudio("gfx-controller-hook-failed");
        }
    }) == LiluAPI::Error::NoError;
}
bool monitorAudioEngines() {
    auto matching = IOService::serviceMatching("IOAudioEngine");
    if (!matching) return false;
    engineNotifier = IOService::addMatchingNotification(gIOFirstPublishNotification, matching, enginePublished, nullptr);
    return engineNotifier != nullptr;
}
}
