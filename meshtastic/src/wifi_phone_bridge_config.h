// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

// This AP exists solely to transport an iPhone Meshtastic TCP session to the
// U184. It is intentionally independent of U184 radio configuration.
struct WifiPhoneBridgeConfig {
    const char *ssid;
    const char *password;
    uint16_t port;
    uint8_t ip[4];
};

static constexpr const char kWifiPhoneBridgeSsid[] = "StickS3-Mesh";
static constexpr const char kWifiPhoneBridgePassword[] = "19961028";
static constexpr uint16_t kWifiPhoneBridgePort = 4403;
static constexpr uint8_t kWifiPhoneBridgeIp[] = {192, 168, 4, 1};

inline WifiPhoneBridgeConfig wifiPhoneBridgeConfig()
{
    return {kWifiPhoneBridgeSsid, kWifiPhoneBridgePassword, kWifiPhoneBridgePort,
            {kWifiPhoneBridgeIp[0], kWifiPhoneBridgeIp[1], kWifiPhoneBridgeIp[2], kWifiPhoneBridgeIp[3]}};
}

inline bool wifiPhoneBridgeConfigIsUsable(const WifiPhoneBridgeConfig &config)
{
    return config.ssid != nullptr && config.ssid[0] != '\0' && config.password != nullptr && config.password[0] != '\0' &&
           config.port != 0 && config.ip[0] != 0;
}
