// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

// A short conversation must render each stored message once. Never wrap its
// final row back to newest message merely to fill screen space.
inline bool transcriptIndexForRow(uint8_t first, uint8_t row, uint8_t count, uint8_t &index)
{
    const uint16_t candidate = static_cast<uint16_t>(first) + row;
    if (candidate >= count) {
        return false;
    }
    index = static_cast<uint8_t>(candidate);
    return true;
}
