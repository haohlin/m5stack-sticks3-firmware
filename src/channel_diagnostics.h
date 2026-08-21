// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// This is a diagnostic identifier, never an encryption key or reversible encoding.
inline uint32_t channelPskFingerprint(const uint8_t *psk, size_t length)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < length; ++i) {
        hash ^= psk[i];
        hash *= 16777619u;
    }
    return hash;
}

inline void describeChannel(const char *name, const uint8_t *psk, size_t length, char *nameOut, size_t nameOutSize,
                            char *fingerprintOut, size_t fingerprintOutSize)
{
    snprintf(nameOut, nameOutSize, "%s", name == nullptr || name[0] == '\0' ? "default" : name);
    snprintf(fingerprintOut, fingerprintOutSize, "%08lx", static_cast<unsigned long>(channelPskFingerprint(psk, length)));
}
