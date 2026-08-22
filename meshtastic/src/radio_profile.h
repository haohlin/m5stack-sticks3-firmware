// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>
// Explicit recovery defaults. Normal StickS3 startup and reconnect paths never
// write these values; U184 keeps its own saved Meshtastic configuration.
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
