#include "ui_model.h"
#include "channel_diagnostics.h"
#include "byte_relay_buffer.h"
#include "debug_command.h"
#include "device_settings.h"
#include "display_sleep.h"
#include "dual_button_bridge_gesture.h"
#include "favorite_nodes.h"
#include "message_store.h"
#include "message_transcript.h"
#include "node_display_name.h"
#include "node_last_heard.h"
#include "node_visibility.h"
#include "notification_tones.h"
#include "quick_replies.h"
#include "radio_profile.h"
#include "target_route.h"
#include "u184_power_cycle.h"
#include "wifi_phone_bridge_config.h"
#include "wifi_phone_bridge_session.h"

#include <assert.h>

int main()
{
    const uint8_t relayFirst[] = {1, 2, 3, 4};
    const uint8_t relaySecond[] = {5, 6, 7};
    ByteRelayBuffer<5> relayBuffer;
    assert(relayBuffer.append(relayFirst, sizeof(relayFirst)) == sizeof(relayFirst));
    assert(relayBuffer.size() == sizeof(relayFirst));
    relayBuffer.consume(2);
    assert(relayBuffer.size() == 2);
    assert(relayBuffer.data()[0] == 3 && relayBuffer.data()[1] == 4);
    assert(relayBuffer.append(relaySecond, sizeof(relaySecond)) == sizeof(relaySecond));
    assert(relayBuffer.size() == 5);
    assert(relayBuffer.append(relaySecond, 1) == 0);
    relayBuffer.consume(5);
    assert(relayBuffer.empty());
    assert(relayBuffer.append(relayFirst, 1) == 1);
    relayBuffer.clear();
    assert(relayBuffer.empty());

    const WifiPhoneBridgeConfig wifiConfig = wifiPhoneBridgeConfig();
    assert(strcmp(wifiConfig.ssid, "StickS3-Mesh") == 0);
    assert(strcmp(wifiConfig.password, "19961028") == 0);
    assert(wifiConfig.port == 4403);
    assert(wifiConfig.ip[0] == 192 && wifiConfig.ip[1] == 168 && wifiConfig.ip[2] == 4 && wifiConfig.ip[3] == 1);
    assert(wifiPhoneBridgeConfigIsUsable(wifiConfig));

    WifiPhoneBridgeSession wifiSession;
    assert(!wifiSession.active());
    assert(wifiSession.start());
    assert(wifiSession.listening());
    assert(!wifiSession.clientConnected());
    assert(wifiSession.acceptClient());
    assert(wifiSession.clientConnected());
    assert(wifiSession.clientDisconnected());
    // Phone TCP probes may disconnect before Meshtastic establishes its real
    // session. AP/listener must survive that probe until user exits Wi-Fi.
    assert(wifiSession.active());
    assert(wifiSession.listening());
    wifiSession.stop();
    assert(!wifiSession.active());

    // Backlight dims after ten seconds, switches fully off after another
    // five, and first press only wakes screen. It must not select anything.
    DisplaySleepController displaySleep;
    assert(displaySleep.state() == DisplaySleepState::Awake);
    assert(displaySleep.update(9999) == DisplaySleepAction::None);
    assert(displaySleep.update(10000) == DisplaySleepAction::Dim);
    assert(displaySleep.state() == DisplaySleepState::Dimmed);
    assert(displaySleep.effectiveBrightnessPercent(75) == 5);
    assert(displaySleep.update(14999) == DisplaySleepAction::None);
    assert(displaySleep.update(15000) == DisplaySleepAction::Off);
    assert(displaySleep.state() == DisplaySleepState::Off);
    assert(displaySleep.effectiveBrightnessPercent(75) == 0);
    assert(displaySleep.noteUserInput(true, 15001) == DisplaySleepAction::Wake);
    assert(displaySleep.state() == DisplaySleepState::Awake);
    assert(displaySleep.consumeWakeInput(true));
    assert(displaySleep.consumeWakeInput(false));
    assert(!displaySleep.consumeWakeInput(false));
    assert(displaySleep.effectiveBrightnessPercent(75) == 75);

    // A+B release selects normal USB bridge; a three-second chord selects
    // guarded recovery and never falls through to normal bridge on release.
    DualButtonBridgeGesture bridgeGesture;
    assert(bridgeGesture.update(false, false) == DualButtonBridgeAction::None);
    assert(bridgeGesture.update(true, false) == DualButtonBridgeAction::None);
    assert(bridgeGesture.update(false, false) == DualButtonBridgeAction::OpenUsbBridge);
    assert(bridgeGesture.update(true, false) == DualButtonBridgeAction::None);
    assert(bridgeGesture.update(true, true) == DualButtonBridgeAction::OpenRecoveryBridge);
    assert(bridgeGesture.update(false, false) == DualButtonBridgeAction::None);

    assert(meshDestinationForTarget(MessageStore::kPrimaryTarget) == kMeshBroadcastNode);
    assert(!targetWantsAcknowledgement(MessageStore::kPrimaryTarget));
    assert(meshDestinationForTarget(0x35362f79) == 0x35362f79);
    assert(targetWantsAcknowledgement(0x35362f79));
    assert(messageTargetForIncoming(kMeshBroadcastNode, 0x35362f79) == MessageStore::kPrimaryTarget);
    assert(messageTargetForIncoming(0x12345678, 0x35362f79) == 0x35362f79);

    char nodeDisplayName[37] = {};
    describeNodeDisplayName("Meshtastic 0e64", "0e64", nodeDisplayName, sizeof(nodeDisplayName));
    assert(strcmp(nodeDisplayName, "Meshtastic 0e64") == 0);
    describeNodeDisplayName("", "0e64", nodeDisplayName, sizeof(nodeDisplayName));
    assert(strcmp(nodeDisplayName, "0e64") == 0);
    describeNodeDisplayName(nullptr, "", nodeDisplayName, sizeof(nodeDisplayName));
    assert(strcmp(nodeDisplayName, "Unknown node") == 0);

    // Chat and node lists keep every U184 favourite plus remote nodes heard
    // during last hour. Expired non-favourites disappear from both lists.
    assert(shouldDisplayU184Node(false, true, false));
    assert(shouldDisplayU184Node(false, false, true));
    assert(!shouldDisplayU184Node(false, false, false));
    assert(!shouldDisplayU184Node(true, true, true));
    assert(u184FavoriteFlag(false, true));
    assert(!u184FavoriteFlag(false, false));
    assert(!u184FavoriteFlag(true, true));
    char lastHeard[24] = {};
    describeU184LastSeen(0, 0, 0, 0, lastHeard, sizeof(lastHeard));
    assert(strcmp(lastHeard, "Last seen: unknown") == 0);
    describeU184LastSeen(1700000000UL, 0, 0, 1700000120UL, lastHeard, sizeof(lastHeard));
    assert(strcmp(lastHeard, "Last seen: 2m") == 0);
    describeU184LastSeen(1700000000UL, 0, 0, 1700007200UL, lastHeard, sizeof(lastHeard));
    assert(strcmp(lastHeard, "Last seen: 2h") == 0);
    describeU184LastSeen(0, 300000UL, 600000UL, 0, lastHeard, sizeof(lastHeard));
    assert(strcmp(lastHeard, "Last seen: 5m") == 0);
    describeU184RelativeAge(1700000000UL, 0, 0, 1700000120UL, lastHeard, sizeof(lastHeard));
    assert(strcmp(lastHeard, "2m") == 0);

    // Removing a node from U184's one-hour active view must not remove the
    // user's saved favourite or the last resolved Meshtastic name.
    FavoriteNodes favourites;
    assert(favourites.count() == 0);
    assert(favourites.add(0x35362f79, "Meshtastic 2f79", "2f79"));
    assert(favourites.count() == 1);
    assert(favourites.contains(0x35362f79));
    const FavoriteNode *favourite = favourites.at(0);
    assert(favourite != nullptr);
    assert(strcmp(favourite->longName, "Meshtastic 2f79") == 0);
    assert(strcmp(favourite->shortName, "2f79") == 0);
    assert(favourites.add(0x35362f79, "Workshop relay", "RLY"));
    assert(favourites.count() == 1);
    favourite = favourites.at(0);
    assert(strcmp(favourite->longName, "Workshop relay") == 0);
    assert(strcmp(favourite->shortName, "RLY") == 0);
    assert(favourites.remove(0x35362f79));
    assert(!favourites.contains(0x35362f79));
    for (uint32_t node = 1; node <= FavoriteNodes::kMaxNodes; ++node) {
        assert(favourites.add(node, "Saved node", "NODE"));
    }
    assert(!favourites.add(FavoriteNodes::kMaxNodes + 1, "Overflow", "FULL"));

    MessageStore messages;
    assert(messages.addIncoming(0x101, 0x75ee0e64, MessageStore::kPrimaryTarget, "channel hello", 10));
    assert(messages.addOutgoing(0x102, 0x0e64, MessageStore::kPrimaryTarget, "channel reply", 20));
    // U184 can replay same packet and echo locally submitted packet. Neither
    // may create another history bubble or another incoming alert.
    assert(!messages.addIncoming(0x101, 0x75ee0e64, MessageStore::kPrimaryTarget, "channel hello", 11));
    assert(!messages.addIncoming(0x102, 0x0e64, MessageStore::kPrimaryTarget, "channel reply", 21));
    assert(messages.addIncoming(0x103, 0x35362f79, 0x35362f79, "direct hello", 30));
    assert(messages.count() == 3);
    assert(messages.countForTarget(MessageStore::kPrimaryTarget) == 2);
    assert(messages.countForTarget(0x35362f79) == 1);
    const MessageRecord *channelLatest = messages.forTarget(MessageStore::kPrimaryTarget, 0);
    assert(channelLatest != nullptr);
    assert(strcmp(channelLatest->text, "channel reply") == 0);
    assert(channelLatest->outgoing);
    const MessageRecord *directLatest = messages.forTarget(0x35362f79, 0);
    assert(directLatest != nullptr);
    assert(strcmp(directLatest->text, "direct hello") == 0);
    assert(!directLatest->outgoing);

    uint8_t transcriptIndex = 0;
    assert(transcriptIndexForRow(0, 0, 1, transcriptIndex));
    assert(transcriptIndex == 0);
    assert(!transcriptIndexForRow(0, 1, 1, transcriptIndex));
    assert(transcriptIndexForRow(1, 0, 3, transcriptIndex));
    assert(transcriptIndex == 1);
    assert(transcriptIndexForRow(1, 1, 3, transcriptIndex));
    assert(transcriptIndex == 2);
    assert(!transcriptIndexForRow(1, 2, 3, transcriptIndex));

    const CardputerRadioProfile profile = cardputerRadioProfile();
    assert(profile.region == 4);
    assert(profile.channelNum == 0);
    assert(profile.frequencyOverrideMHz == 478.875f);
    assert(kU184HardwareMaxTransmitPowerDbm == 22);
    assert(kCnRuntimeTransmitPowerDbm == 22);
    assert(profile.transmitPowerDbm == 22);
    assert(profile.rxBoostedGain);
    assert(profile.hopLimit == 7);
    assert(profile.primaryChannelName[0] == 'm');
    assert(profile.primaryChannelPsk == 1);
    assert(parseDebugCommand("status") == DebugCommand::Status);
    assert(parseDebugCommand("nodes") == DebugCommand::Nodes);
    assert(parseDebugCommand("send") == DebugCommand::Send);
    assert(parseDebugCommand("restore-cn470-defaults") == DebugCommand::RestoreCn470Defaults);
    assert(parseDebugCommand("apply-profile") == DebugCommand::Unknown);
    assert(parseDebugCommand("bridge") == DebugCommand::EnterBridge);
    assert(parseDebugCommand("flash-bridge") == DebugCommand::EnterFlashBridge);
    assert(parseDebugCommand("wifi-bridge") == DebugCommand::EnterWifiBridge);
    assert(parseDebugCommand("cycle-u184") == DebugCommand::CycleU184);
    assert(parseDebugCommand("unknown") == DebugCommand::Unknown);

    // Notification sounds must distinguish inbound traffic, local queue
    // acceptance, and a verified direct-message acknowledgement.
    const ToneSequence &incomingTone = notificationTone(NotificationTone::IncomingMessage);
    assert(toneDurationMs(incomingTone) >= 1800);
    assert(toneDurationMs(incomingTone) <= 2200);
    const ToneSequence &queuedTone = notificationTone(NotificationTone::MessageQueued);
    assert(toneDurationMs(queuedTone) >= 300);
    const ToneSequence &deliveredTone = notificationTone(NotificationTone::DirectMessageDelivered);
    assert(toneDurationMs(deliveredTone) >= 300);
    const ToneSequence &pulseIncoming = notificationTone(NotificationTone::IncomingMessage, RingTone::Pulse);
    assert(toneDurationMs(pulseIncoming) >= 1800);
    const ToneSequence &orbitIncoming = notificationTone(NotificationTone::IncomingMessage, RingTone::Orbit);
    assert(toneDurationMs(orbitIncoming) >= 1800);
    const ToneSequence &cascadeIncoming = notificationTone(NotificationTone::IncomingMessage, RingTone::Cascade);
    assert(toneDurationMs(cascadeIncoming) >= 1800);

    DeviceSettings settings;
    assert(settings.brightnessPercent == 75);
    assert(settings.ringEnabled);
    assert(settings.sendTone == RingTone::Retro);
    assert(settings.receiveTone == RingTone::Retro);
    assert(adjustDeviceSetting(settings, DeviceSetting::Brightness));
    assert(settings.brightnessPercent == 5);
    assert(adjustDeviceSetting(settings, DeviceSetting::Brightness));
    assert(settings.brightnessPercent == 25);
    assert(adjustDeviceSetting(settings, DeviceSetting::Brightness));
    assert(settings.brightnessPercent == 50);
    assert(adjustDeviceSetting(settings, DeviceSetting::Brightness));
    assert(settings.brightnessPercent == 75);
    assert(displayBrightness(5) == 13);
    assert(adjustDeviceSetting(settings, DeviceSetting::RingEnabled));
    assert(!settings.ringEnabled);
    assert(strcmp(notificationVolumeName(settings.notificationVolume), "NORMAL") == 0);
    assert(adjustDeviceSetting(settings, DeviceSetting::NotificationVolume));
    assert(strcmp(notificationVolumeName(settings.notificationVolume), "LOUD") == 0);
    assert(adjustDeviceSetting(settings, DeviceSetting::SendTone));
    assert(settings.sendTone == RingTone::Pulse);
    assert(adjustDeviceSetting(settings, DeviceSetting::ReceiveTone));
    assert(settings.receiveTone == RingTone::Pulse);
    assert(strcmp(ringToneName(RingTone::Chime), "CHIME") == 0);
    assert(strcmp(ringToneName(RingTone::Orbit), "ORBIT") == 0);
    DeviceSettings malformedSettings;
    malformedSettings.brightnessPercent = 99;
    malformedSettings.sendTone = static_cast<RingTone>(99);
    const DeviceSettings repaired = normalizedDeviceSettings(malformedSettings);
    assert(repaired.brightnessPercent == 75);
    assert(repaired.sendTone == RingTone::Retro);

    // Short replies include practical mesh traffic plus personal replies for
    // family conversation, without needing a phone keyboard.
    assert(quickReplyCount() >= 20);
    assert(strcmp(quickReplyAt(11), "I love you") == 0);
    assert(strcmp(quickReplyAt(12), "It's done") == 0);
    assert(strcmp(quickReplyAt(13), "Excuse me") == 0);

    assert(isMatchingDirectMessageAck(0x1234, 0x8899, 0x7788, 0x8899, 0x7788, 0x1234, true));
    assert(!isMatchingDirectMessageAck(0x1234, 0x8899, 0x7788, 0x8899, 0x7788, 0x1234, false));
    assert(!isMatchingDirectMessageAck(0x1234, 0x8899, 0x7788, 0x1234, 0x7788, 0x1234, true));
    assert(!isMatchingDirectMessageAck(0x1234, 0x8899, 0x7788, 0x8899, 0x7788, 0, true));

    const U184PowerCycleTiming powerCycle = u184PowerCycleTiming();
    assert(powerCycle.isolateUart);
    assert(powerCycle.powerOffMs >= 1000);
    assert(powerCycle.powerOnMs >= 2000);

    const uint8_t testPsk[] = {'h', 'e', 'l', 'l', 'o'};
    char channelName[13] = {};
    char fingerprint[9] = {};
    describeChannel("mesh-HZW", testPsk, sizeof(testPsk), channelName, sizeof(channelName), fingerprint, sizeof(fingerprint));
    assert(strcmp(channelName, "mesh-HZW") == 0);
    assert(strcmp(fingerprint, "4f9f2cab") == 0);
    assert(strlen(fingerprint) == 8);

    describeChannel("", testPsk, sizeof(testPsk), channelName, sizeof(channelName), fingerprint, sizeof(fingerprint));
    assert(strcmp(channelName, "default") == 0);

    assert(firstVisibleIndex(0, 0, 4) == 0);
    assert(firstVisibleIndex(0, 4, 4) == 0);
    assert(firstVisibleIndex(4, 5, 4) == 1);
    assert(firstVisibleIndex(7, 8, 4) == 4);

    UiModel model;
    model.setTargetCount(5); // primary channel plus four remote nodes
    model.setNodeCount(4);   // local U184 plus three remote nodes
    model.setSelectedMessageCount(4);

    // Root uses A for tabs and B for contextual entry; primary channel remains
    // index zero in the one combined chat list.
    assert(model.page() == UiPage::Chats);
    assert(model.level() == UiLevel::Root);
    assert(model.tapB() == UiAction::OpenChatList);
    assert(model.level() == UiLevel::ChatList);
    assert(model.targetIndex() == 0);
    assert(model.tapB() == UiAction::None);
    assert(model.targetIndex() == 1);
    assert(model.tapB() == UiAction::None);
    assert(model.targetIndex() == 2);
    assert(model.tapA() == UiAction::OpenConversation);
    assert(model.level() == UiLevel::Conversation);
    assert(model.messageIndex() == 0);

    // Conversation is a scrollable transcript; A selects reply, B scrolls.
    assert(model.tapB() == UiAction::None);
    assert(model.messageIndex() == 1);
    assert(!model.revealLatestIncoming(0x35362f79, MessageStore::kPrimaryTarget));
    assert(model.messageIndex() == 1);
    assert(model.revealLatestIncoming(0x35362f79, 0x35362f79));
    assert(model.messageIndex() == 0);
    assert(model.tapA() == UiAction::OpenReplyComposer);
    assert(model.level() == UiLevel::ReplyComposer);
    assert(model.templateIndex() == 0);
    assert(model.tapB() == UiAction::None);
    assert(model.templateIndex() == 1);
    assert(model.tapA() == UiAction::SendSelectedTemplate);
    model.finishReply();
    assert(model.level() == UiLevel::Conversation);
    assert(model.messageIndex() == 0);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::ChatList);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::Root);
    assert(model.page() == UiPage::Chats);

    // B hold is accelerated in-place scrolling. It never starts a reply or
    // sends a message, avoiding accidental radio traffic from a held button.
    assert(model.tapB() == UiAction::OpenChatList);
    assert(model.targetIndex() == 2);
    assert(model.fastScroll() == UiAction::None);
    assert(model.targetIndex() == 3);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::Root);

    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Mesh);
    model.setNodeCount(11); // local U184 plus ten active remote nodes
    assert(model.tapB() == UiAction::OpenNodeList);
    assert(model.level() == UiLevel::NodeList);
    assert(model.nodeIndex() == 0);
    assert(model.fastScroll() == UiAction::None);
    assert(model.nodeIndex() == 1);
    for (uint8_t index = 2; index < 11; ++index) {
        assert(model.fastScroll() == UiAction::None);
        assert(model.nodeIndex() == index);
    }
    assert(model.fastScroll() == UiAction::None);
    assert(model.nodeIndex() == 0);
    assert(model.fastScroll() == UiAction::None);
    assert(model.nodeIndex() == 1);
    assert(model.tapA() == UiAction::OpenNodeDetails);
    assert(model.level() == UiLevel::NodeDetails);
    assert(model.tapB() == UiAction::ToggleFavorite);
    assert(model.tapA() == UiAction::OpenConversation);
    assert(model.level() == UiLevel::Conversation);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::NodeDetails);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::NodeList);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::Root);
    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Radio);
    // Radio profile remains read-only. B opens local display/alert settings.
    assert(model.fastScroll() == UiAction::None);
    assert(model.tapB() == UiAction::OpenSetup);
    assert(model.level() == UiLevel::Setup);
    assert(model.setupIndex() == 0);
    assert(model.tapA() == UiAction::AdjustSetupSetting);
    assert(model.tapB() == UiAction::None);
    assert(model.setupIndex() == 1);
    assert(model.fastScroll() == UiAction::None);
    assert(model.setupIndex() == 2);
    assert(model.fastScroll() == UiAction::None);
    assert(model.setupIndex() == 3);
    assert(model.fastScroll() == UiAction::None);
    assert(model.setupIndex() == 4);
    assert(model.fastScroll() == UiAction::None);
    assert(model.setupIndex() == 0);
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::Root);
    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Wifi);
    // Wi-Fi is a root tab. B opens a separate submenu, so starting a phone
    // bridge remains deliberate and cannot happen while cycling tabs.
    assert(model.tapB() == UiAction::OpenWifiMenu);
    assert(model.level() == UiLevel::WifiMenu);
    assert(model.wifiMenuIndex() == 0);
    assert(model.tapA() == UiAction::ToggleWifiBridge);
    assert(model.level() == UiLevel::WifiMenu);
    assert(model.tapB() == UiAction::None);
    assert(model.wifiMenuIndex() == 1);
    assert(model.tapA() == UiAction::None);
    assert(model.level() == UiLevel::Root);
    assert(model.page() == UiPage::Wifi);
    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Chats);
}
