// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

enum class WifiPhoneBridgeState : uint8_t { Stopped, Listening, Connected };

// Encodes ownership policy separately from ESP32 Wi-Fi calls: one iPhone
// session owns U184 UART, and its disconnect returns ownership to Stick UI.
class WifiPhoneBridgeSession {
  public:
    bool start()
    {
        if (state_ != WifiPhoneBridgeState::Stopped) {
            return false;
        }
        state_ = WifiPhoneBridgeState::Listening;
        return true;
    }

    bool acceptClient()
    {
        if (state_ != WifiPhoneBridgeState::Listening) {
            return false;
        }
        state_ = WifiPhoneBridgeState::Connected;
        return true;
    }

    bool clientDisconnected()
    {
        if (state_ != WifiPhoneBridgeState::Connected) {
            return false;
        }
        // TCP connection ownership is temporary. The enabled AP remains
        // listening until user explicitly leaves Wi-Fi bridge mode.
        state_ = WifiPhoneBridgeState::Listening;
        return true;
    }

    void stop() { state_ = WifiPhoneBridgeState::Stopped; }

    bool active() const { return state_ != WifiPhoneBridgeState::Stopped; }
    bool listening() const { return state_ == WifiPhoneBridgeState::Listening; }
    bool clientConnected() const { return state_ == WifiPhoneBridgeState::Connected; }

  private:
    WifiPhoneBridgeState state_ = WifiPhoneBridgeState::Stopped;
};
