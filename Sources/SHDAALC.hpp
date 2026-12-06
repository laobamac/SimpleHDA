//
//  SHDAALC.hpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#pragma once
#include <stdint.h>
class KernelPatcher;
class OSDictionary;
class IORegistryEntry;
struct KextPatch;
struct CodecModInfo;
namespace shda {
extern const char alcPinConfiguration[];
bool initializeALC();
bool prepareExternalALCLayout();
OSDictionary *alcConfiguration();
bool compatibleALCResource(uint32_t, uint32_t);
bool compatibleALCPatch(const KextPatch &);
void applyALCPatch(KernelPatcher &, const KextPatch &);
bool validateALCLayout(IORegistryEntry *, const CodecModInfo *, uint32_t, uint32_t, uint32_t);
void recordALCResource(IORegistryEntry *, bool, uint32_t);
bool belongsToController(IORegistryEntry *, IORegistryEntry *);
}
