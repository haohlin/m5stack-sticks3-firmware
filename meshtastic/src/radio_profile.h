// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>
#include <string.h>

// U184-CN470 hardware and current upstream CN profile both allow 22 dBm.
// This profile is applied through authenticated Meshtastic admin messages and
// read back after every reboot; no on-device control can alter it.
constexpr int8_t kU184HardwareMaxTransmitPowerDbm = 22;
constexpr int8_t kCnRuntimeTransmitPowerDbm = kU184HardwareMaxTransmitPowerDbm;

struct CardputerRadioProfile {
    uint8_t region;
    uint8_t channelNum;
    float frequencyOverrideMHz;
    int8_t transmitPowerDbm;
    bool rxBoostedGain;
    uint8_t hopLimit;
    const char *primaryChannelName;
    uint8_t primaryChannelPsk;
};

inline CardputerRadioProfile cardputerRadioProfile()
{
    return {
        4,
        0,
        478.875f,
        kCnRuntimeTransmitPowerDbm,
        true,
        7,
        "mesh-HZW",
        1,
    };
}

inline bool lockedPrimaryChannelMatches(const char *name, const uint8_t *psk, size_t pskLength)
{
    const CardputerRadioProfile profile = cardputerRadioProfile();
    return name != nullptr && psk != nullptr && strcmp(name, profile.primaryChannelName) == 0 && pskLength == 1 &&
           psk[0] == profile.primaryChannelPsk;
}
