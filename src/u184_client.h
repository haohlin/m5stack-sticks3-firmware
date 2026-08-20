// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <Meshtastic.h>

#include "meshtastic/admin.pb.h"

struct U184Node {
    uint32_t nodeNum = 0;
    char longName[37] = "Unknown";
    char shortName[5] = "";
    uint32_t lastHeard = 0;
    bool isMine = false;
};

class U184Client {
  public:
    void begin(int8_t rxPin, int8_t txPin, uint32_t baud);
    void loop(uint32_t now);

    bool ready() const { return handshake_ == Handshake::Ready; }
    bool configKnown() const { return configKnown_; }
    bool requestNodes();
    bool sendText(const char *text);
    bool applyCardputerCn36Profile();

    uint8_t nodeCount() const { return nodeCount_; }
    const U184Node *node(uint8_t index) const { return index < nodeCount_ ? &nodes_[index] : nullptr; }
    const char *latestText() const { return latestText_; }
    const char *latestFrom() const { return latestFrom_; }
    uint32_t latestReceivedMs() const { return latestReceivedMs_; }
    const char *lastStatus() const { return lastStatus_; }
    const meshtastic_Config_LoRaConfig &lora() const { return lora_; }

  private:
    enum class Handshake : uint8_t { Idle, Config, ConfigHeartbeat, Nodes, Session, Ready };

    static constexpr uint32_t kConfigNonce = 69420;
    static constexpr uint32_t kNodesNonce = 69421;
    static constexpr size_t kFrameBufferSize = 516;
    static constexpr uint8_t kMaxNodes = 24;

    bool sendToRadio(const meshtastic_ToRadio &toRadio);
    bool sendWantConfig(uint32_t nonce);
    bool sendHeartbeat();
    bool sendAdmin(const meshtastic_AdminMessage &admin, bool wantResponse = true);
    bool requestSession();
    void consumeFrame(uint32_t now, const uint8_t *payload, size_t length);
    void consumePacket(uint32_t now, const meshtastic_MeshPacket &packet);
    void consumeAdmin(const meshtastic_Data_payload_t &payload);
    void setStatus(const char *text);

    Handshake handshake_ = Handshake::Idle;
    uint32_t handshakeDeadlineMs_ = 0;
    uint32_t myNodeNum_ = 0;
    uint8_t frame_[kFrameBufferSize] = {};
    size_t frameSize_ = 0;
    U184Node nodes_[kMaxNodes] = {};
    uint8_t nodeCount_ = 0;
    meshtastic_Config_LoRaConfig lora_ = meshtastic_Config_LoRaConfig_init_default;
    bool configKnown_ = false;
    meshtastic_AdminMessage_session_passkey_t sessionPasskey_ = {};
    char latestText_[161] = "No messages yet";
    char latestFrom_[12] = "mesh";
    uint32_t latestReceivedMs_ = 0;
    char lastStatus_[34] = "starting";
};
