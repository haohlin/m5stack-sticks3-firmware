// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdio.h>

inline void describeNodeDisplayName(const char *longName, const char *shortName, char *output, size_t outputSize)
{
    if (output == nullptr || outputSize == 0) {
        return;
    }
    if (longName != nullptr && longName[0] != '\0') {
        snprintf(output, outputSize, "%s", longName);
        return;
    }
    if (shortName != nullptr && shortName[0] != '\0') {
        snprintf(output, outputSize, "%s", shortName);
        return;
    }
    snprintf(output, outputSize, "%s", "Unknown node");
}
