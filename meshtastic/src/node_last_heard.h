// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
inline void describeRelativeElapsed(uint32_t elapsedSeconds, char *output, size_t outputSize)
{
    if (output == nullptr || outputSize == 0) {
        return;
    }
    if (elapsedSeconds < 60) {
        snprintf(output, outputSize, "%s", "now");
        return;
    }
    if (elapsedSeconds < 60UL * 60UL) {
        snprintf(output, outputSize, "%lum", static_cast<unsigned long>(elapsedSeconds / 60UL));
        return;
    }
    if (elapsedSeconds < 24UL * 60UL * 60UL) {
        snprintf(output, outputSize, "%luh", static_cast<unsigned long>(elapsedSeconds / (60UL * 60UL)));
        return;
    }
    snprintf(output, outputSize, "%lud", static_cast<unsigned long>(elapsedSeconds / (24UL * 60UL * 60UL)));
}

inline void describeU184RelativeAge(uint32_t lastHeardEpoch, uint32_t lastLivePacketMs, uint32_t nowMs,
                                    uint32_t nowEpoch, char *output, size_t outputSize)
{
    if (output == nullptr || outputSize == 0) {
        return;
    }
    constexpr uint32_t kPlausibleEpoch = 1577836800UL;
    if (lastHeardEpoch >= kPlausibleEpoch && nowEpoch >= kPlausibleEpoch) {
        const uint32_t elapsedSeconds = nowEpoch >= lastHeardEpoch ? nowEpoch - lastHeardEpoch : 0;
        describeRelativeElapsed(elapsedSeconds, output, outputSize);
        return;
    }
    if (lastLivePacketMs != 0) {
        describeRelativeElapsed(static_cast<uint32_t>(nowMs - lastLivePacketMs) / 1000UL, output, outputSize);
        return;
    }
    snprintf(output, outputSize, "%s", "unknown");
}

inline void describeU184LastSeen(uint32_t lastHeardEpoch, uint32_t lastLivePacketMs, uint32_t nowMs,
                                 uint32_t nowEpoch, char *output, size_t outputSize)
{
    if (output == nullptr || outputSize == 0) {
        return;
    }
    char relative[8] = {};
    describeU184RelativeAge(lastHeardEpoch, lastLivePacketMs, nowMs, nowEpoch, relative, sizeof(relative));
    snprintf(output, outputSize, "Last seen: %s", relative);
}
