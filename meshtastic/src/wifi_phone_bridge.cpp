// SPDX-License-Identifier: GPL-3.0-or-later

#include "wifi_phone_bridge.h"

bool WifiPhoneBridge::start()
{
    if (!session_.start()) {
        return false;
    }
    phoneToRadio_.clear();
    radioToPhone_.clear();

    const WifiPhoneBridgeConfig config = wifiPhoneBridgeConfig();
    const IPAddress address(config.ip[0], config.ip[1], config.ip[2], config.ip[3]);
    const IPAddress subnet(255, 255, 255, 0);

    WiFi.mode(WIFI_AP);
    if (!WiFi.softAPConfig(address, address, subnet) || !WiFi.softAP(config.ssid, config.password)) {
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_OFF);
        session_.stop();
        return false;
    }

    server_.begin();
    return true;
}

void WifiPhoneBridge::stop()
{
    if (client_) {
        client_.stop();
    }
    server_.end();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    session_.stop();
    phoneToRadio_.clear();
    radioToPhone_.clear();
}

void WifiPhoneBridge::rejectAdditionalClients()
{
    if (!server_.hasClient()) {
        return;
    }
    WiFiClient rejected = server_.available();
    if (rejected) {
        rejected.stop();
    }
}

void WifiPhoneBridge::pump(HardwareSerial &radio)
{
    uint8_t buffer[kBurstSize] = {};

    if (!phoneToRadio_.empty()) {
        phoneToRadio_.consume(radio.write(phoneToRadio_.data(), phoneToRadio_.size()));
    }
    if (phoneToRadio_.empty() && client_.available()) {
        size_t requested = static_cast<size_t>(client_.available());
        if (requested > phoneToRadio_.free()) {
            requested = phoneToRadio_.free();
        }
        if (requested > sizeof(buffer)) {
            requested = sizeof(buffer);
        }
        const int received = client_.read(buffer, requested);
        if (received > 0) {
            phoneToRadio_.append(buffer, static_cast<size_t>(received));
            phoneToRadio_.consume(radio.write(phoneToRadio_.data(), phoneToRadio_.size()));
        }
    }

    if (!radioToPhone_.empty()) {
        radioToPhone_.consume(client_.write(radioToPhone_.data(), radioToPhone_.size()));
    }
    if (radioToPhone_.empty() && radio.available()) {
        size_t requested = static_cast<size_t>(radio.available());
        if (requested > radioToPhone_.free()) {
            requested = radioToPhone_.free();
        }
        if (requested > sizeof(buffer)) {
            requested = sizeof(buffer);
        }
        const size_t received = radio.readBytes(buffer, requested);
        if (received != 0) {
            radioToPhone_.append(buffer, received);
            radioToPhone_.consume(client_.write(radioToPhone_.data(), radioToPhone_.size()));
        }
    }
}

bool WifiPhoneBridge::loop(HardwareSerial &radio)
{
    if (!session_.active()) {
        return false;
    }

    if (session_.listening()) {
        if (server_.hasClient()) {
            WiFiClient candidate = server_.available();
            if (candidate) {
                client_ = candidate;
                client_.setNoDelay(true);
                session_.acceptClient();
            }
        }
        return true;
    }

    rejectAdditionalClients();
    pump(radio);
    if (client_.connected() || client_.available()) {
        return true;
    }

    client_.stop();
    phoneToRadio_.clear();
    radioToPhone_.clear();
    session_.clientDisconnected();
    return true;
}
