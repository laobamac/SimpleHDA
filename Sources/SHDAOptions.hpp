//
//  SHDAOptions.hpp
//  SimpleHDA
//
//  Created by laobamac on 2026/12/6.
//  Copyright © 2026 laobamac. All rights reserved.
//
#pragma once
#include <stddef.h>
#include <stdint.h>

class IORegistryEntry;
namespace shda {
enum class Backend : uint8_t { Native, Voodoo };
struct LayoutArgument {
    uint32_t value {};
    bool present {};
    bool valid {};
};
inline bool argumentSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
inline bool argumentEqual(const char *a, size_t length, const char *b) {
    size_t i = 0;
    while (b[i]) { if (i == length || a[i] != b[i]) return false; ++i; }
    return i == length;
}
inline bool bootFlag(const char *args, const char *name) {
    if (!args) return false;
    while (*args) {
        while (argumentSpace(*args)) ++args;
        const char *start = args;
        while (*args && !argumentSpace(*args) && *args != '=') ++args;
        if (argumentEqual(start, static_cast<size_t>(args - start), name)) return true;
        while (*args && !argumentSpace(*args)) ++args;
    }
    return false;
}
inline bool parseLayoutNumber(const char *start, size_t length, uint32_t &out) {
    if (!length) return false;
    unsigned base = 10;
    size_t i = 0;
    if (length > 2 && start[0] == '0' && (start[1] == 'x' || start[1] == 'X')) { base = 16; i = 2; }
    else if (length > 1 && start[0] == '0') { base = 8; i = 1; }
    uint32_t value = 0;
    for (; i < length; ++i) {
        unsigned digit;
        char c = start[i];
        if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a') + 10;
        else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A') + 10;
        else return false;
        if (digit >= base || value > (UINT32_MAX - digit) / base) return false;
        value = value * base + digit;
    }
    out = value;
    return true;
}
inline LayoutArgument bootLayout(const char *args, const char *name) {
    LayoutArgument result;
    if (!args) return result;
    while (*args) {
        while (argumentSpace(*args)) ++args;
        const char *start = args;
        while (*args && !argumentSpace(*args) && *args != '=') ++args;
        bool match = argumentEqual(start, static_cast<size_t>(args - start), name);
        bool equals = *args == '=';
        if (equals) ++args;
        const char *value = args;
        while (*args && !argumentSpace(*args)) ++args;
        if (match) {
            result = {};
            result.present = true;
            result.valid = equals && parseLayoutNumber(value, static_cast<size_t>(args - value), result.value);
        }
    }
    return result;
}
inline LayoutArgument selectBootLayout(const char *args, const char *&source) {
    auto value = bootLayout(args, "shdaid");
    if (value.valid) { source = "shdaid"; return value; }
    value = bootLayout(args, "alcid");
    if (value.valid) { source = "alcid"; return value; }
    source = "device-property";
    return {};
}
void initializeOptions();
Backend selectedBackend();
void selectExternalALC(const char *);
const char *externalALC();
bool embeddedALCEnabled();
bool layoutOverride(uint32_t &);
bool readLayoutProperty(IORegistryEntry *, const char *, uint32_t &);
void normalizeLayoutProperty(IORegistryEntry *, const char *);
void recordLayout(IORegistryEntry *, uint32_t, const char *);
bool audioEnabled();
void enableAudio();
void disableAudio(const char *);
}
