//
//  SHDAVoodooStart.cpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#include <mach/kmod.h>
#include "SHDAVoodoo.hpp"

extern "C" {
kern_return_t SimpleHDAVoodoo_start(kmod_info_t *, void *) {
    return shda::voodooEnabled() ? KERN_SUCCESS : KERN_FAILURE;
}
kern_return_t SimpleHDAVoodoo_stop(kmod_info_t *, void *) { return KERN_FAILURE; }
}
