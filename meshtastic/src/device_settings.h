// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

enum class RingTone : uint8_t {
    Retro,
    Pulse,
    Chime,
};

enum class DeviceSetting : uint8_t {
    Brightness,
    RingEnabled,
    SendTone,
    ReceiveTone,
};

struct DeviceSettings {
    uint8_t brightnessPercent = 75;
    bool ringEnabled = true;
    RingTone sendTone = RingTone::Retro;
    RingTone receiveTone = RingTone::Retro;
};

inline bool isKnownRingTone(RingTone tone)
{
    return tone == RingTone::Retro || tone == RingTone::Pulse || tone == RingTone::Chime;
}

inline bool isSupportedBrightness(uint8_t percent)
{
    return percent == 25 || percent == 50 || percent == 75 || percent == 100;
}

inline DeviceSettings normalizedDeviceSettings(DeviceSettings settings)
{
    if (!isSupportedBrightness(settings.brightnessPercent)) {
        settings.brightnessPercent = 75;
    }
    if (!isKnownRingTone(settings.sendTone)) {
        settings.sendTone = RingTone::Retro;
    }
    if (!isKnownRingTone(settings.receiveTone)) {
        settings.receiveTone = RingTone::Retro;
    }
    return settings;
}

inline uint8_t displayBrightness(uint8_t percent)
{
    return static_cast<uint8_t>((static_cast<uint16_t>(percent) * 255 + 50) / 100);
}

inline const char *ringToneName(RingTone tone)
{
    switch (tone) {
    case RingTone::Retro:
        return "RETRO";
    case RingTone::Pulse:
        return "PULSE";
    case RingTone::Chime:
        return "CHIME";
    }
    return "RETRO";
}

inline RingTone nextRingTone(RingTone tone)
{
    switch (tone) {
    case RingTone::Retro:
        return RingTone::Pulse;
    case RingTone::Pulse:
        return RingTone::Chime;
    case RingTone::Chime:
        return RingTone::Retro;
    }
    return RingTone::Retro;
}

inline bool adjustDeviceSetting(DeviceSettings &settings, DeviceSetting setting)
{
    settings = normalizedDeviceSettings(settings);
    switch (setting) {
    case DeviceSetting::Brightness:
        switch (settings.brightnessPercent) {
        case 25:
            settings.brightnessPercent = 50;
            break;
        case 50:
            settings.brightnessPercent = 75;
            break;
        case 75:
            settings.brightnessPercent = 100;
            break;
        default:
            settings.brightnessPercent = 25;
            break;
        }
        return true;
    case DeviceSetting::RingEnabled:
        settings.ringEnabled = !settings.ringEnabled;
        return true;
    case DeviceSetting::SendTone:
        settings.sendTone = nextRingTone(settings.sendTone);
        return true;
    case DeviceSetting::ReceiveTone:
        settings.receiveTone = nextRingTone(settings.receiveTone);
        return true;
    }
    return false;
}
