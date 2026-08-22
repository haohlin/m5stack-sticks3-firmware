#include "ui_model.h"
#include "channel_diagnostics.h"
#include "debug_command.h"
#include "device_settings.h"
#include "favorite_nodes.h"
#include "message_store.h"
#include "node_display_name.h"
#include "notification_tones.h"
#include "radio_profile.h"
#include "target_route.h"
#include "u184_power_cycle.h"

#include <assert.h>

int main()
{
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
    messages.addIncoming(0x75ee0e64, MessageStore::kPrimaryTarget, "channel hello", 10);
    messages.addOutgoing(MessageStore::kPrimaryTarget, "channel reply", 20);
    messages.addIncoming(0x35362f79, 0x35362f79, "direct hello", 30);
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
    assert(parseDebugCommand("cycle-u184") == DebugCommand::CycleU184);
    assert(parseDebugCommand("unknown") == DebugCommand::Unknown);

    // Notification sounds must distinguish inbound traffic, local queue
    // acceptance, and a verified direct-message acknowledgement.
    const ToneSequence &incomingTone = notificationTone(NotificationTone::IncomingMessage);
    assert(incomingTone.noteCount == 3);
    assert(incomingTone.notes[0].frequencyHz == 784);
    assert(incomingTone.notes[2].frequencyHz == 1319);
    const ToneSequence &queuedTone = notificationTone(NotificationTone::MessageQueued);
    assert(queuedTone.noteCount == 1);
    assert(queuedTone.notes[0].durationMs == 45);
    const ToneSequence &deliveredTone = notificationTone(NotificationTone::DirectMessageDelivered);
    assert(deliveredTone.noteCount == 2);
    assert(deliveredTone.notes[1].frequencyHz == 1760);
    const ToneSequence &pulseIncoming = notificationTone(NotificationTone::IncomingMessage, RingTone::Pulse);
    assert(pulseIncoming.noteCount == 2);
    assert(pulseIncoming.notes[0].frequencyHz == 988);

    DeviceSettings settings;
    assert(settings.brightnessPercent == 75);
    assert(settings.ringEnabled);
    assert(settings.sendTone == RingTone::Retro);
    assert(settings.receiveTone == RingTone::Retro);
    assert(adjustDeviceSetting(settings, DeviceSetting::Brightness));
    assert(settings.brightnessPercent == 100);
    assert(adjustDeviceSetting(settings, DeviceSetting::Brightness));
    assert(settings.brightnessPercent == 25);
    assert(displayBrightness(settings.brightnessPercent) == 64);
    assert(adjustDeviceSetting(settings, DeviceSetting::RingEnabled));
    assert(!settings.ringEnabled);
    assert(adjustDeviceSetting(settings, DeviceSetting::SendTone));
    assert(settings.sendTone == RingTone::Pulse);
    assert(adjustDeviceSetting(settings, DeviceSetting::ReceiveTone));
    assert(settings.receiveTone == RingTone::Pulse);
    assert(strcmp(ringToneName(RingTone::Chime), "CHIME") == 0);
    DeviceSettings malformedSettings;
    malformedSettings.brightnessPercent = 99;
    malformedSettings.sendTone = static_cast<RingTone>(99);
    const DeviceSettings repaired = normalizedDeviceSettings(malformedSettings);
    assert(repaired.brightnessPercent == 75);
    assert(repaired.sendTone == RingTone::Retro);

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
    assert(model.holdA() == UiAction::None);
    assert(model.level() == UiLevel::Root);
    assert(model.tapA() == UiAction::None);
    assert(model.page() == UiPage::Chats);
    assert(model.holdA() == UiAction::OpenUsbBridge);
}
