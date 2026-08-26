// SPDX-License-Identifier: GPL-3.0-or-later

#include "u184_client.h"

#include "channel_diagnostics.h"
#include "node_display_name.h"
#include "node_visibility.h"
#include "notification_tones.h"
#include "radio_profile.h"
#include "target_route.h"

#include <algorithm>
#include <math.h>
#include <string.h>
#include <time.h>

namespace {

constexpr uint8_t kMagic0 = 0x94;
constexpr uint8_t kMagic1 = 0xc3;
constexpr size_t kFrameHeaderSize = 4;
constexpr size_t kMaxPhonePayload = 512;
constexpr uint32_t kHandshakeSettleMs = 120;
constexpr float kRadiansPerDegree = 0.01745329251994329577f;
constexpr float kEarthRadiusKm = 6371.0f;

} // namespace

void U184Client::begin(int8_t rxPin, int8_t txPin, uint32_t baud)
{
    Serial1.begin(baud, SERIAL_8N1, rxPin, txPin);
    frameSize_ = 0;
    nodeCount_ = 0;
    stagedNodeCount_ = 0;
    refreshFavoriteNodes();
    nodeRefreshInProgress_ = false;
    nodeRevision_ = 0;
    initialNodeRefreshPending_ = false;
    lastHeartbeatMs_ = 0;
    myNodeNum_ = 0;
    lora_ = meshtastic_Config_LoRaConfig_init_default;
    configKnown_ = false;
    channelKnown_ = false;
    snprintf(primaryChannelName_, sizeof(primaryChannelName_), "%s", "unknown");
    snprintf(primaryPskFingerprint_, sizeof(primaryPskFingerprint_), "%s", "--------");
    primaryPskLength_ = 0;
    metadataKnown_ = false;
    snprintf(firmwareVersion_, sizeof(firmwareVersion_), "%s", "unknown");
    hardwareModel_ = _meshtastic_HardwareModel_MIN;
    queueKnown_ = false;
    lastQueueResult_ = -1;
    queueFree_ = 0;
    queueMax_ = 0;
    lastQueuedMessageId_ = 0;
    pendingDirectMessageId_ = 0;
    pendingDirectMessagePeer_ = 0;
    lastDeliveredMessageId_ = 0;
    sessionPasskey_.size = 0;
    handshake_ = Handshake::Config;
    setStatus("requesting config");
    sendWantConfig(kConfigNonce);
    // A power cycle can make the first request arrive before the RAK3172 is
    // ready. Keep retrying until a complete config snapshot arrives.
    handshakeDeadlineMs_ = millis() + kConfigRetryDelayMs;
}

bool U184Client::sendToRadio(const meshtastic_ToRadio &toRadio)
{
    uint8_t frame[kFrameBufferSize] = {kMagic0, kMagic1, 0, 0};
    pb_ostream_t stream = pb_ostream_from_buffer(frame + kFrameHeaderSize, kMaxPhonePayload);
    if (!pb_encode(&stream, meshtastic_ToRadio_fields, &toRadio)) {
        setStatus("encode failed");
        return false;
    }
    frame[2] = static_cast<uint8_t>(stream.bytes_written >> 8);
    frame[3] = static_cast<uint8_t>(stream.bytes_written & 0xff);
    return Serial1.write(frame, stream.bytes_written + kFrameHeaderSize) == stream.bytes_written + kFrameHeaderSize;
}

bool U184Client::sendWantConfig(uint32_t nonce)
{
    meshtastic_ToRadio toRadio = meshtastic_ToRadio_init_default;
    toRadio.which_payload_variant = meshtastic_ToRadio_want_config_id_tag;
    toRadio.want_config_id = nonce;
    return sendToRadio(toRadio);
}

bool U184Client::sendHeartbeat(uint32_t now)
{
    meshtastic_ToRadio toRadio = meshtastic_ToRadio_init_default;
    toRadio.which_payload_variant = meshtastic_ToRadio_heartbeat_tag;
    toRadio.heartbeat = meshtastic_Heartbeat_init_default;
    const bool sent = sendToRadio(toRadio);
    if (sent) {
        lastHeartbeatMs_ = now;
    }
    return sent;
}

bool U184Client::sendAdmin(const meshtastic_AdminMessage &admin, bool wantResponse)
{
    if (myNodeNum_ == 0) {
        setStatus("node id unavailable");
        return false;
    }

    meshtastic_MeshPacket packet = meshtastic_MeshPacket_init_default;
    packet.from = 0;
    packet.to = myNodeNum_;
    packet.id = esp_random();
    if (packet.id == 0) {
        packet.id = 1;
    }
    packet.channel = 0;
    packet.want_ack = true;
    packet.which_payload_variant = meshtastic_MeshPacket_decoded_tag;
    packet.decoded.portnum = meshtastic_PortNum_ADMIN_APP;
    packet.decoded.want_response = wantResponse;
    pb_ostream_t stream = pb_ostream_from_buffer(packet.decoded.payload.bytes, sizeof(packet.decoded.payload.bytes));
    if (!pb_encode(&stream, meshtastic_AdminMessage_fields, &admin)) {
        setStatus("admin encode failed");
        return false;
    }
    packet.decoded.payload.size = stream.bytes_written;

    meshtastic_ToRadio toRadio = meshtastic_ToRadio_init_default;
    toRadio.which_payload_variant = meshtastic_ToRadio_packet_tag;
    toRadio.packet = packet;
    return sendToRadio(toRadio);
}

bool U184Client::requestSession()
{
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_default;
    admin.which_payload_variant = meshtastic_AdminMessage_get_owner_request_tag;
    admin.get_owner_request = true;
    return sendAdmin(admin);
}

bool U184Client::requestNodes()
{
    if (!ready()) {
        setStatus("not ready");
        return false;
    }
    if (nodeRefreshInProgress_) {
        return false;
    }
    beginNodeRefresh();
    setStatus("refreshing nodes");
    if (!sendWantConfig(kNodesNonce)) {
        nodeRefreshInProgress_ = false;
        return false;
    }
    return true;
}

bool U184Client::sendText(const char *text)
{
    return sendTextToTarget(text, MessageStore::kPrimaryTarget);
}

bool U184Client::sendTextToTarget(const char *text, uint32_t target)
{
    if (!ready() || text == nullptr || text[0] == '\0') {
        setStatus("not ready");
        return false;
    }

    meshtastic_MeshPacket packet = meshtastic_MeshPacket_init_default;
    packet.id = esp_random();
    if (packet.id == 0) {
        packet.id = 1;
    }
    packet.to = meshDestinationForTarget(target);
    packet.channel = 0;
    packet.want_ack = targetWantsAcknowledgement(target);
    packet.which_payload_variant = meshtastic_MeshPacket_decoded_tag;
    packet.decoded.portnum = meshtastic_PortNum_TEXT_MESSAGE_APP;
    const size_t length = std::min(strlen(text), sizeof(packet.decoded.payload.bytes));
    memcpy(packet.decoded.payload.bytes, text, length);
    packet.decoded.payload.size = length;

    meshtastic_ToRadio toRadio = meshtastic_ToRadio_init_default;
    toRadio.which_payload_variant = meshtastic_ToRadio_packet_tag;
    toRadio.packet = packet;
    const bool sent = sendToRadio(toRadio);
    if (sent) {
        messages_.addOutgoing(packet.id, myNodeNum_, target, text, millis());
        lastQueuedMessageId_ = packet.id;
        if (targetWantsAcknowledgement(target)) {
            pendingDirectMessageId_ = packet.id;
            pendingDirectMessagePeer_ = target;
        }
    }
    setStatus(sent ? "message queued" : "send failed");
    return sent;
}

bool U184Client::toggleFavorite(const U184Node &node)
{
    if (!ready() || sessionPasskey_.size != sizeof(sessionPasskey_.bytes) || node.isMine || node.nodeNum == 0) {
        setStatus("admin session unavailable");
        return false;
    }

    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_default;
    admin.which_payload_variant = node.favorite ? meshtastic_AdminMessage_remove_favorite_node_tag
                                                  : meshtastic_AdminMessage_set_favorite_node_tag;
    if (node.favorite) {
        admin.remove_favorite_node = node.nodeNum;
    } else {
        admin.set_favorite_node = node.nodeNum;
    }
    admin.session_passkey = sessionPasskey_;
    const bool sent = sendAdmin(admin);
    setStatus(sent ? "favorite sync requested" : "favorite sync failed");
    if (sent) {
        requestNodes();
    }
    return sent;
}

bool U184Client::takeFavoriteNodesChanged()
{
    const bool changed = favoriteNodesChanged_;
    favoriteNodesChanged_ = false;
    return changed;
}

uint8_t U184Client::knownRemoteNodeCount() const
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (!nodes_[i].isMine) {
            ++count;
        }
    }
    return count;
}

bool U184Client::nodeIsActive(const U184Node &node, uint32_t now) const
{
    if (node.isMine) {
        return false;
    }
    if (node.lastLivePacketMs != 0 && static_cast<uint32_t>(now - node.lastLivePacketMs) <= kActiveWindowMs) {
        return true;
    }
    const time_t hostWallTime = time(nullptr);
    if (node.lastHeard >= kPlausibleEpoch && hostWallTime >= static_cast<time_t>(kPlausibleEpoch)) {
        const uint32_t nowEpoch = static_cast<uint32_t>(hostWallTime);
        return nowEpoch >= node.lastHeard && nowEpoch - node.lastHeard <= kActiveWindowMs;
    }
    return false;
}

uint8_t U184Client::visibleRemoteNodeCount(uint32_t now) const
{
    uint8_t count = 0;
    while (count < kMaxVisibleRemoteNodes && visibleRemoteNode(count, now) != nullptr) {
        ++count;
    }
    return count;
}

const U184Node *U184Client::nodeForNumber(uint32_t nodeNum) const
{
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodes_[i].nodeNum == nodeNum) {
            return &nodes_[i];
        }
    }
    return nullptr;
}

const U184Node *U184Client::visibleRemoteNode(uint8_t index, uint32_t now) const
{
    uint8_t visible = 0;
    for (uint8_t favoriteIndex = 0; favoriteIndex < favorites_.count(); ++favoriteIndex) {
        const FavoriteNode *favorite = favorites_.at(favoriteIndex);
        if (favorite == nullptr || favorite->nodeNum == myNodeNum_) {
            continue;
        }
        if (visible++ == index) {
            const U184Node *current = nodeForNumber(favorite->nodeNum);
            return current != nullptr ? current : &staleFavoriteNodes_[favoriteIndex];
        }
    }
    for (uint8_t i = 0; i < nodeCount_ && visible < kMaxVisibleRemoteNodes; ++i) {
        const U184Node &node = nodes_[i];
        if (!node.favorite && shouldDisplayU184Node(node.isMine, node.favorite, nodeIsActive(node, now))) {
            if (visible++ == index) {
                return &node;
            }
        }
    }
    return nullptr;
}

void U184Client::refreshFavoriteNodes()
{
    for (uint8_t index = 0; index < kMaxVisibleRemoteNodes; ++index) {
        memset(&staleFavoriteNodes_[index], 0, sizeof(staleFavoriteNodes_[index]));
    }
    FavoriteNodes sourceFavorites;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        U184Node &node = nodes_[i];
        node.staleFavorite = false;
        if (node.favorite) {
            sourceFavorites.add(node.nodeNum, node.longName, node.shortName);
        }
    }
    favorites_ = sourceFavorites;
    for (uint8_t favoriteIndex = 0; favoriteIndex < favorites_.count(); ++favoriteIndex) {
        const FavoriteNode *favorite = favorites_.at(favoriteIndex);
        if (favorite == nullptr || nodeForNumber(favorite->nodeNum) != nullptr) {
            continue;
        }
        U184Node &stale = staleFavoriteNodes_[favoriteIndex];
        stale.nodeNum = favorite->nodeNum;
        snprintf(stale.longName, sizeof(stale.longName), "%s", favorite->longName);
        snprintf(stale.shortName, sizeof(stale.shortName), "%s", favorite->shortName);
        stale.favorite = true;
        stale.staleFavorite = true;
    }
}

uint8_t U184Client::visibleNodeCount(uint32_t now) const
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodes_[i].isMine) {
            ++count;
            break;
        }
    }
    return static_cast<uint8_t>(count + visibleRemoteNodeCount(now));
}

const U184Node *U184Client::visibleNode(uint8_t index, uint32_t now) const
{
    const U184Node *mine = nullptr;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodes_[i].isMine) {
            mine = &nodes_[i];
            break;
        }
    }
    if (mine != nullptr) {
        if (index == 0) {
            return mine;
        }
        --index;
    }

    return visibleRemoteNode(index, now);
}

uint8_t U184Client::targetCount(uint32_t now) const
{
    return static_cast<uint8_t>(1 + visibleRemoteNodeCount(now));
}

const U184Node *U184Client::targetNodeAt(uint8_t index, uint32_t now) const
{
    return index == 0 ? nullptr : visibleRemoteNode(index - 1, now);
}

bool U184Client::targetIsFavorite(uint8_t index, uint32_t now) const
{
    const U184Node *node = targetNodeAt(index, now);
    return node != nullptr && node->favorite;
}

uint8_t U184Client::activeNodeCount(uint32_t now) const
{
    uint8_t count = 0;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodeIsActive(nodes_[i], now)) {
            ++count;
        }
    }
    return count;
}

void U184Client::nodeDisplayName(uint32_t nodeNum, char *name, size_t nameSize) const
{
    if (name == nullptr || nameSize == 0) {
        return;
    }
    for (uint8_t index = 0; index < favorites_.count(); ++index) {
        const FavoriteNode *favorite = favorites_.at(index);
        if (favorite != nullptr && favorite->nodeNum == nodeNum) {
            describeNodeDisplayName(favorite->longName, favorite->shortName, name, nameSize);
            return;
        }
    }
    const U184Node *node = nodeForNumber(nodeNum);
    if (node != nullptr) {
        describeNodeDisplayName(node->longName, node->shortName, name, nameSize);
        return;
    }
    describeNodeDisplayName(nullptr, nullptr, name, nameSize);
}

bool U184Client::targetAt(uint8_t index, uint32_t &target, char *name, size_t nameSize, bool &active, uint32_t now) const
{
    if (name == nullptr || nameSize == 0) {
        return false;
    }
    if (index == 0) {
        target = MessageStore::kPrimaryTarget;
        snprintf(name, nameSize, "%s", channelKnown_ ? primaryChannelName_ : "primary");
        active = ready();
        return true;
    }

    const U184Node *node = visibleRemoteNode(index - 1, now);
    if (node != nullptr) {
        target = node->nodeNum;
        nodeDisplayName(node->nodeNum, name, nameSize);
        active = nodeIsActive(*node, now);
        return true;
    }
    return false;
}

uint8_t U184Client::targetIndexForNode(uint32_t nodeNum, uint32_t now) const
{
    for (uint8_t index = 0; index < visibleRemoteNodeCount(now); ++index) {
        const U184Node *node = visibleRemoteNode(index, now);
        if (node != nullptr && node->nodeNum == nodeNum) {
            return static_cast<uint8_t>(index + 1);
        }
    }
    return 0;
}

float U184Client::distanceToMineKm(uint32_t nodeNum) const
{
    const U184Node *mine = nullptr;
    const U184Node *target = nullptr;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodes_[i].isMine) {
            mine = &nodes_[i];
        }
        if (nodes_[i].nodeNum == nodeNum) {
            target = &nodes_[i];
        }
    }
    if (mine == nullptr || target == nullptr || !mine->hasPosition || !target->hasPosition) {
        return -1.0f;
    }
    const float latitude1 = static_cast<float>(mine->latitudeI) / 10000000.0f * kRadiansPerDegree;
    const float latitude2 = static_cast<float>(target->latitudeI) / 10000000.0f * kRadiansPerDegree;
    const float deltaLatitude = latitude2 - latitude1;
    const float deltaLongitude = (static_cast<float>(target->longitudeI - mine->longitudeI) / 10000000.0f) *
                                 kRadiansPerDegree;
    const float a = sinf(deltaLatitude / 2.0f) * sinf(deltaLatitude / 2.0f) +
                    cosf(latitude1) * cosf(latitude2) * sinf(deltaLongitude / 2.0f) * sinf(deltaLongitude / 2.0f);
    return kEarthRadiusKm * 2.0f * atan2f(sqrtf(a), sqrtf(1.0f - a));
}

bool U184Client::restoreCn470Defaults()
{
    if (!ready() || !configKnown_ || sessionPasskey_.size != sizeof(sessionPasskey_.bytes)) {
        setStatus("admin session unavailable");
        return false;
    }

    const CardputerRadioProfile profile = cardputerRadioProfile();

    meshtastic_AdminMessage channelAdmin = meshtastic_AdminMessage_init_default;
    channelAdmin.which_payload_variant = meshtastic_AdminMessage_set_channel_tag;
    channelAdmin.set_channel.index = 0;
    channelAdmin.set_channel.has_settings = true;
    channelAdmin.set_channel.role = meshtastic_Channel_Role_PRIMARY;
    snprintf(channelAdmin.set_channel.settings.name, sizeof(channelAdmin.set_channel.settings.name), "%s",
             profile.primaryChannelName);
    channelAdmin.set_channel.settings.psk.size = 1;
    channelAdmin.set_channel.settings.psk.bytes[0] = profile.primaryChannelPsk;
    channelAdmin.set_channel.settings.uplink_enabled = true;
    channelAdmin.set_channel.settings.downlink_enabled = true;
    channelAdmin.session_passkey = sessionPasskey_;
    if (!sendAdmin(channelAdmin)) {
        setStatus("defaults channel failed");
        return false;
    }

    meshtastic_AdminMessage configAdmin = meshtastic_AdminMessage_init_default;
    configAdmin.which_payload_variant = meshtastic_AdminMessage_set_config_tag;
    configAdmin.set_config.which_payload_variant = meshtastic_Config_lora_tag;
    configAdmin.set_config.payload_variant.lora = lora_;
    configAdmin.set_config.payload_variant.lora.region = meshtastic_Config_LoRaConfig_RegionCode_CN;
    configAdmin.set_config.payload_variant.lora.channel_num = profile.channelNum;
    configAdmin.set_config.payload_variant.lora.override_frequency = profile.frequencyOverrideMHz;
    configAdmin.set_config.payload_variant.lora.tx_power = profile.transmitPowerDbm;
    configAdmin.set_config.payload_variant.lora.sx126x_rx_boosted_gain = profile.rxBoostedGain;
    configAdmin.set_config.payload_variant.lora.hop_limit = profile.hopLimit;
    configAdmin.set_config.payload_variant.lora.use_preset = true;
    configAdmin.set_config.payload_variant.lora.modem_preset = meshtastic_Config_LoRaConfig_ModemPreset_LONG_FAST;
    configAdmin.session_passkey = sessionPasskey_;

    const bool sent = sendAdmin(configAdmin);
    setStatus(sent ? "CN470 defaults applied" : "defaults sync failed");
    if (sent) {
        handshake_ = Handshake::Config;
        handshakeDeadlineMs_ = millis() + kConfigRetryDelayMs;
    }
    return sent;
}

void U184Client::loop(uint32_t now)
{
    while (Serial1.available()) {
        if (frameSize_ == sizeof(frame_)) {
            frameSize_ = 0;
            setStatus("frame overflow");
        }
        frame_[frameSize_++] = static_cast<uint8_t>(Serial1.read());
    }

    while (frameSize_ >= kFrameHeaderSize) {
        if (frame_[0] != kMagic0 || frame_[1] != kMagic1) {
            memmove(frame_, frame_ + 1, --frameSize_);
            continue;
        }
        const size_t length = (static_cast<size_t>(frame_[2]) << 8) | frame_[3];
        if (length > kMaxPhonePayload) {
            frameSize_ = 0;
            setStatus("invalid frame");
            break;
        }
        if (frameSize_ < length + kFrameHeaderSize) {
            break;
        }
        consumeFrame(now, frame_ + kFrameHeaderSize, length);
        const size_t remaining = frameSize_ - length - kFrameHeaderSize;
        memmove(frame_, frame_ + length + kFrameHeaderSize, remaining);
        frameSize_ = remaining;
    }

    if (ready() && initialNodeRefreshPending_ && !nodeRefreshInProgress_) {
        initialNodeRefreshPending_ = false;
        requestNodes();
    }

    if (ready() && static_cast<uint32_t>(now - lastHeartbeatMs_) >= kHeartbeatIntervalMs) {
        sendHeartbeat(now);
    }

    if (handshake_ == Handshake::ConfigHeartbeat && now >= handshakeDeadlineMs_) {
        sendHeartbeat(now);
        handshake_ = Handshake::Nodes;
        handshakeDeadlineMs_ = now + kHandshakeSettleMs;
    } else if (handshake_ == Handshake::Nodes && handshakeDeadlineMs_ != 0 && now >= handshakeDeadlineMs_) {
        handshakeDeadlineMs_ = 0;
        beginNodeRefresh();
        sendWantConfig(kNodesNonce);
    } else if (handshake_ == Handshake::Config && handshakeDeadlineMs_ != 0 && now >= handshakeDeadlineMs_) {
        handshakeDeadlineMs_ = 0;
        sendWantConfig(kConfigNonce);
    }
}

void U184Client::consumeFrame(uint32_t now, const uint8_t *payload, size_t length)
{
    meshtastic_FromRadio fromRadio = meshtastic_FromRadio_init_default;
    pb_istream_t stream = pb_istream_from_buffer(payload, length);
    if (!pb_decode(&stream, meshtastic_FromRadio_fields, &fromRadio)) {
        setStatus("decode failed");
        return;
    }

    switch (fromRadio.which_payload_variant) {
    case meshtastic_FromRadio_my_info_tag:
        myNodeNum_ = fromRadio.my_info.my_node_num;
        refreshFavoriteNodes();
        break;
    case meshtastic_FromRadio_node_info_tag: {
        const meshtastic_NodeInfo &source = fromRadio.node_info;
        // Node-only config uses staging, preserving visible cached nodes until
        // U184 has sent config_complete_id for a whole replacement snapshot.
        if (nodeRefreshInProgress_) {
            addNode(source, stagedNodes_, stagedNodeCount_);
        } else if (handshake_ == Handshake::Ready) {
            addNode(source, nodes_, nodeCount_);
            refreshFavoriteNodes();
            ++nodeRevision_;
        }
        break;
    }
    case meshtastic_FromRadio_config_tag:
        if (fromRadio.config.which_payload_variant == meshtastic_Config_lora_tag) {
            lora_ = fromRadio.config.payload_variant.lora;
            configKnown_ = true;
            char status[34] = {};
            snprintf(status, sizeof(status), "LoRa r%u ch%u", static_cast<unsigned>(lora_.region),
                     static_cast<unsigned>(lora_.channel_num));
            setStatus(status);
        }
        break;
    case meshtastic_FromRadio_channel_tag: {
        const meshtastic_Channel &channel = fromRadio.channel;
        if (channel.index == 0 && channel.role == meshtastic_Channel_Role_PRIMARY && channel.has_settings) {
            describeChannel(channel.settings.name, channel.settings.psk.bytes, channel.settings.psk.size, primaryChannelName_,
                            sizeof(primaryChannelName_), primaryPskFingerprint_, sizeof(primaryPskFingerprint_));
            primaryPskLength_ = channel.settings.psk.size;
            channelKnown_ = true;
        }
        break;
    }
    case meshtastic_FromRadio_metadata_tag:
        snprintf(firmwareVersion_, sizeof(firmwareVersion_), "%s", fromRadio.metadata.firmware_version);
        hardwareModel_ = fromRadio.metadata.hw_model;
        metadataKnown_ = true;
        break;
    case meshtastic_FromRadio_queueStatus_tag:
        queueKnown_ = true;
        lastQueueResult_ = fromRadio.queueStatus.res;
        queueFree_ = fromRadio.queueStatus.free;
        queueMax_ = fromRadio.queueStatus.maxlen;
        break;
    case meshtastic_FromRadio_packet_tag:
        consumePacket(now, fromRadio.packet);
        break;
    case meshtastic_FromRadio_config_complete_id_tag:
        if (fromRadio.config_complete_id == kConfigNonce) {
            handshake_ = Handshake::ConfigHeartbeat;
            handshakeDeadlineMs_ = now + kHandshakeSettleMs;
        } else if (fromRadio.config_complete_id == kNodesNonce && handshake_ == Handshake::Nodes) {
            commitNodeRefresh();
            handshake_ = Handshake::Session;
            handshakeDeadlineMs_ = 0;
            char status[34] = {};
            snprintf(status, sizeof(status), "nodes %u; auth", static_cast<unsigned>(nodeCount_));
            setStatus(status);
            if (!requestSession()) {
                setStatus("session request failed");
            }
        } else if (fromRadio.config_complete_id == kNodesNonce) {
            commitNodeRefresh();
            setStatus("nodes refreshed");
        }
        break;
    case meshtastic_FromRadio_rebooted_tag:
        handshake_ = Handshake::Config;
        handshakeDeadlineMs_ = now + kConfigRetryDelayMs;
        myNodeNum_ = 0;
        nodeCount_ = 0;
        stagedNodeCount_ = 0;
        nodeRefreshInProgress_ = false;
        initialNodeRefreshPending_ = false;
        sessionPasskey_.size = 0;
        refreshFavoriteNodes();
        setStatus("U184 rebooted");
        break;
    default:
        break;
    }
}

void U184Client::consumePacket(uint32_t now, const meshtastic_MeshPacket &packet)
{
    if (packet.which_payload_variant != meshtastic_MeshPacket_decoded_tag) {
        return;
    }
    if (ready() && packet.from != 0 && !markNodeLive(packet.from, now)) {
        // Sender is already known by U184. Pull its authoritative NodeInfo
        // now instead of waiting for periodic refresh or a text payload.
        requestNodes();
    }
    if (packet.decoded.portnum == meshtastic_PortNum_ROUTING_APP) {
        meshtastic_Routing routing = meshtastic_Routing_init_default;
        pb_istream_t stream = pb_istream_from_buffer(packet.decoded.payload.bytes, packet.decoded.payload.size);
        const bool routingDecoded = pb_decode(&stream, meshtastic_Routing_fields, &routing);
        const bool deliverySucceeded = routingDecoded && routing.error_reason == meshtastic_Routing_Error_NONE;
        if (isMatchingDirectMessageAck(pendingDirectMessageId_, pendingDirectMessagePeer_, myNodeNum_, packet.from, packet.to,
                                       packet.decoded.request_id, deliverySucceeded)) {
            lastDeliveredMessageId_ = pendingDirectMessageId_;
            pendingDirectMessageId_ = 0;
            pendingDirectMessagePeer_ = 0;
            setStatus("direct delivered");
            return;
        }
    }
    if (packet.decoded.portnum == meshtastic_PortNum_TEXT_MESSAGE_APP ||
        packet.decoded.portnum == meshtastic_PortNum_TEXT_MESSAGE_COMPRESSED_APP) {
        const size_t length = std::min(static_cast<size_t>(packet.decoded.payload.size), sizeof(latestText_) - 1);
        memcpy(latestText_, packet.decoded.payload.bytes, length);
        latestText_[length] = '\0';
        nodeDisplayName(packet.from, latestFrom_, sizeof(latestFrom_));
        const uint32_t target = messageTargetForIncoming(packet.to, packet.from);
        if (messages_.addIncoming(packet.id, packet.from, target, latestText_, now)) {
            latestReceivedMs_ = now;
            setStatus("message received");
        }
    } else if (packet.decoded.portnum == meshtastic_PortNum_NODEINFO_APP) {
        meshtastic_User user = meshtastic_User_init_default;
        pb_istream_t stream = pb_istream_from_buffer(packet.decoded.payload.bytes, packet.decoded.payload.size);
        if (packet.from != 0 && pb_decode(&stream, meshtastic_User_fields, &user)) {
            // Same live identity source used by Meshtastic's NodeInfoModule:
            // NODEINFO_APP payload is a User record owned by packet.from.
            updateNodeIdentity(packet.from, user, now);
        }
    } else if (packet.decoded.portnum == meshtastic_PortNum_ADMIN_APP) {
        consumeAdmin(now, packet.decoded.payload);
    }
}

void U184Client::consumeAdmin(uint32_t now, const meshtastic_Data_payload_t &payload)
{
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_default;
    pb_istream_t stream = pb_istream_from_buffer(payload.bytes, payload.size);
    if (!pb_decode(&stream, meshtastic_AdminMessage_fields, &admin)) {
        return;
    }
    if (admin.session_passkey.size == sizeof(sessionPasskey_.bytes)) {
        sessionPasskey_ = admin.session_passkey;
    }
    if (admin.which_payload_variant == meshtastic_AdminMessage_get_owner_response_tag && sessionPasskey_.size != 0) {
        handshake_ = Handshake::Ready;
        initialNodeRefreshPending_ = true;
        setStatus("ready");
    }
}

void U184Client::beginNodeRefresh()
{
    stagedNodeCount_ = 0;
    memset(stagedNodes_, 0, sizeof(stagedNodes_));
    nodeRefreshInProgress_ = true;
}

void U184Client::commitNodeRefresh()
{
    if (!nodeRefreshInProgress_) {
        return;
    }
    // A config refresh is cached NodeDB data, not a new mesh reception.
    // Preserve local live-packet timestamps so 1-hour active state does not
    // disappear every 30 seconds on an U184 without wall-clock time.
    for (uint8_t stagedIndex = 0; stagedIndex < stagedNodeCount_; ++stagedIndex) {
        for (uint8_t currentIndex = 0; currentIndex < nodeCount_; ++currentIndex) {
            if (stagedNodes_[stagedIndex].nodeNum == nodes_[currentIndex].nodeNum) {
                stagedNodes_[stagedIndex].lastLivePacketMs = nodes_[currentIndex].lastLivePacketMs;
                break;
            }
        }
    }
    const bool changed = nodeCount_ != stagedNodeCount_ ||
                         memcmp(nodes_, stagedNodes_, sizeof(U184Node) * stagedNodeCount_) != 0;
    memcpy(nodes_, stagedNodes_, sizeof(nodes_));
    nodeCount_ = stagedNodeCount_;
    nodeRefreshInProgress_ = false;
    refreshFavoriteNodes();
    if (changed) {
        ++nodeRevision_;
    }
}

void U184Client::addNode(const meshtastic_NodeInfo &source, U184Node *nodes, uint8_t &count)
{
    uint8_t index = count;
    for (uint8_t i = 0; i < count; ++i) {
        if (nodes[i].nodeNum == source.num) {
            index = i;
            break;
        }
    }
    if (index == count) {
        if (count >= kMaxNodes) {
            return;
        }
        ++count;
    }
    const uint32_t lastLivePacketMs = nodes[index].lastLivePacketMs;
    U184Node &node = nodes[index];
    memset(&node, 0, sizeof(node));
    node.lastLivePacketMs = lastLivePacketMs;
    node.nodeNum = source.num;
    node.lastHeard = source.last_heard;
    node.snr = source.snr;
    node.viaMqtt = source.via_mqtt;
    node.hasHopsAway = source.has_hops_away;
    node.hopsAway = source.hops_away;
    node.isMine = source.num == myNodeNum_;
    node.favorite = u184FavoriteFlag(node.isMine, source.is_favorite);
    node.hasPosition = source.has_position && source.position.has_latitude_i && source.position.has_longitude_i;
    node.latitudeI = source.position.latitude_i;
    node.longitudeI = source.position.longitude_i;
    node.hasDeviceMetrics = source.has_device_metrics;
    node.batteryLevel = source.device_metrics.battery_level;
    node.voltage = source.device_metrics.voltage;
    if (source.has_user) {
        snprintf(node.longName, sizeof(node.longName), "%s", source.user.long_name);
        snprintf(node.shortName, sizeof(node.shortName), "%s", source.user.short_name);
        node.hardwareModel = source.user.hw_model;
        node.role = source.user.role;
    }
    if (node.longName[0] == '\0') {
        if (node.shortName[0] != '\0') {
            snprintf(node.longName, sizeof(node.longName), "%s", node.shortName);
        } else {
            snprintf(node.longName, sizeof(node.longName), "%s", "Unknown node");
        }
    }
}

void U184Client::updateNodeIdentity(uint32_t nodeNum, const meshtastic_User &user, uint32_t now)
{
    if (user.long_name[0] == '\0' && user.short_name[0] == '\0') {
        return;
    }
    U184Node *node = nullptr;
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodes_[i].nodeNum == nodeNum) {
            node = &nodes_[i];
            break;
        }
    }
    if (node == nullptr) {
        if (nodeCount_ >= kMaxNodes) {
            return;
        }
        node = &nodes_[nodeCount_++];
        memset(node, 0, sizeof(*node));
        node->nodeNum = nodeNum;
        node->isMine = nodeNum == myNodeNum_;
    }

    const bool changed = strcmp(node->longName, user.long_name) != 0 || strcmp(node->shortName, user.short_name) != 0 ||
                         node->hardwareModel != user.hw_model || node->role != user.role;
    snprintf(node->longName, sizeof(node->longName), "%s", user.long_name);
    snprintf(node->shortName, sizeof(node->shortName), "%s", user.short_name);
    node->hardwareModel = user.hw_model;
    node->role = user.role;
    if (node->longName[0] == '\0') {
        describeNodeDisplayName(nullptr, node->shortName, node->longName, sizeof(node->longName));
    }
    node->lastLivePacketMs = now;
    refreshFavoriteNodes();
    if (changed) {
        ++nodeRevision_;
    }
}

bool U184Client::markNodeLive(uint32_t nodeNum, uint32_t now)
{
    for (uint8_t i = 0; i < nodeCount_; ++i) {
        if (nodes_[i].nodeNum == nodeNum) {
            nodes_[i].lastLivePacketMs = now;
            return true;
        }
    }
    return false;
}

void U184Client::setStatus(const char *text)
{
    if (strcmp(lastStatus_, text) != 0) {
        Serial.printf("[U184] %s\n", text);
    }
    snprintf(lastStatus_, sizeof(lastStatus_), "%s", text);
}
