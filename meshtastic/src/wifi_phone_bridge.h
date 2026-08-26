// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <Arduino.h>
#include <WiFi.h>

#include "byte_relay_buffer.h"
#include "wifi_phone_bridge_config.h"
#include "wifi_phone_bridge_session.h"

// ESP32 Wi-Fi transport for one iPhone Meshtastic TCP connection. U184 keeps
// PhoneAPI and persistent configuration ownership; this class relays bytes.
class WifiPhoneBridge {
  public:
    bool start();
    void stop();

    // Returns false only after bridge stop/failure. A connected iPhone may
    // disconnect and reconnect while AP listener retains U184 UART ownership.
    bool loop(HardwareSerial &radio);

    bool active() const { return session_.active(); }
    bool clientConnected() const { return session_.clientConnected(); }
    const char *ssid() const { return wifiPhoneBridgeConfig().ssid; }
    const char *password() const { return wifiPhoneBridgeConfig().password; }
    uint16_t port() const { return wifiPhoneBridgeConfig().port; }

  private:
    static constexpr size_t kBurstSize = 512;

    void pump(HardwareSerial &radio);
    void rejectAdditionalClients();

    WifiPhoneBridgeSession session_;
    WiFiServer server_{kWifiPhoneBridgePort};
    WiFiClient client_;
    ByteRelayBuffer<kBurstSize> phoneToRadio_;
    ByteRelayBuffer<kBurstSize> radioToPhone_;
};
