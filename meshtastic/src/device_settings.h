// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

enum class RingTone : uint8_t {
    Retro,
    Pulse,
    Chime,
    Orbit,
    Cascade,
};

enum class DeviceSetting : uint8_t {
    Brightness,
    RingEnabled,
    NotificationVolume,
    SendTone,
    ReceiveTone,
};

struct DeviceSettings {
    uint8_t brightnessPercent = 75;
    bool ringEnabled = true;
    uint8_t notificationVolume = 64;
    RingTone sendTone = RingTone::Retro;
    RingTone receiveTone = RingTone::Retro;
};

inline bool isKnownRingTone(RingTone tone)
{
    return tone == RingTone::Retro || tone == RingTone::Pulse || tone == RingTone::Chime || tone == RingTone::Orbit ||
           tone == RingTone::Cascade;
}

inline bool isSupportedBrightness(uint8_t percent)
{
    return percent == 5 || percent == 25 || percent == 50 || percent == 75;
}

inline bool isSupportedNotificationVolume(uint8_t volume)
{
    return volume == 20 || volume == 40 || volume == 64 || volume == 96;
}

inline DeviceSettings normalizedDeviceSettings(DeviceSettings settings)
{
    if (!isSupportedBrightness(settings.brightnessPercent)) {
        settings.brightnessPercent = 75;
    }
    if (!isSupportedNotificationVolume(settings.notificationVolume)) {
        settings.notificationVolume = 64;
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
    case RingTone::Orbit:
        return "ORBIT";
    case RingTone::Cascade:
        return "CASCADE";
    }
    return "RETRO";
}

inline const char *notificationVolumeName(uint8_t volume)
{
    switch (volume) {
    case 20:
        return "QUIET";
    case 40:
        return "SOFT";
    case 64:
        return "NORMAL";
    case 96:
        return "LOUD";
    }
    return "NORMAL";
}

inline RingTone nextRingTone(RingTone tone)
{
    switch (tone) {
    case RingTone::Retro:
        return RingTone::Pulse;
    case RingTone::Pulse:
        return RingTone::Chime;
    case RingTone::Chime:
        return RingTone::Orbit;
    case RingTone::Orbit:
        return RingTone::Cascade;
    case RingTone::Cascade:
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
        case 5:
            settings.brightnessPercent = 25;
            break;
        case 25:
            settings.brightnessPercent = 50;
            break;
        case 50:
            settings.brightnessPercent = 75;
            break;
        default:
            settings.brightnessPercent = 5;
            break;
        }
        return true;
    case DeviceSetting::RingEnabled:
        settings.ringEnabled = !settings.ringEnabled;
        return true;
    case DeviceSetting::NotificationVolume:
        switch (settings.notificationVolume) {
        case 20:
            settings.notificationVolume = 40;
            break;
        case 40:
            settings.notificationVolume = 64;
            break;
        case 64:
            settings.notificationVolume = 96;
            break;
        default:
            settings.notificationVolume = 20;
            break;
        }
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
