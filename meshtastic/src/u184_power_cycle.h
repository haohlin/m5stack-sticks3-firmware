// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

struct U184PowerCycleTiming {
    bool isolateUart;
    uint32_t powerOffMs;
    uint32_t powerOnMs;
};

inline U184PowerCycleTiming u184PowerCycleTiming()
{
    return {
        true,
        1200,
        2200,
    };
}
