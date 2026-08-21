// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>
#include <string.h>

// U184-CN470 hardware can drive 22 dBm.  Meshtastic's upstream CN470 profile
// currently accepts 19 dBm, so this is the effective on-air value that an
// authenticated U184 can persist and report after every reboot.
constexpr int8_t kU184HardwareMaxTransmitPowerDbm = 22;
constexpr int8_t kCnRuntimeTransmitPowerDbm = 19;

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
