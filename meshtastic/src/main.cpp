// SPDX-License-Identifier: GPL-3.0-or-later

#include <M5Unified.h>
#include <Preferences.h>
#include <time.h>

#include "debug_command.h"
#include "device_settings.h"
#include "display_sleep.h"
#include "dual_button_bridge_gesture.h"
#include "message_transcript.h"
#include "node_last_heard.h"
#include "notification_tones.h"
#include "quick_replies.h"
#include "radio_profile.h"
#include "u184_client.h"
#include "u184_power_cycle.h"
#include "ui_model.h"
#include "wifi_phone_bridge.h"

namespace {

constexpr int8_t kU184RxPin = 10;
constexpr int8_t kU184TxPin = 9;
constexpr uint32_t kU184Baud = 115200;
constexpr uint32_t kHoldMs = 1000;
constexpr uint32_t kFastScrollRepeatMs = 120;
constexpr uint32_t kNodeRefreshIntervalMs = 30000;
constexpr uint32_t kRecoveryModeHoldMs = 3000;
constexpr uint32_t kRecoveryBootHoldMs = 4000;
constexpr uint32_t kFlashBridgeIdleExitMs = 5000;
constexpr size_t kBridgeBurst = 512;
constexpr size_t kU184UartBufferSize = 2048;
constexpr uint8_t kChatRows = 4;
constexpr uint8_t kTranscriptRows = 3;
constexpr uint8_t kTemplateRows = 6;
constexpr int16_t kStatusBarHeight = 14;
constexpr int16_t kStatusTextX = 15;
constexpr int16_t kBatteryWidth = 22;
constexpr int16_t kPortraitWidth = 135;
constexpr uint8_t kStatusTextMaxCharacters = 9; // "24/24 REC"
constexpr uint16_t kFocusedRowColor = 0x0018;
constexpr uint16_t kIncomingBubbleColor = 0x1245;
constexpr uint16_t kOutgoingBubbleColor = 0x210d;

static_assert(kStatusTextX + kStatusTextMaxCharacters * 6 <= kPortraitWidth - kBatteryWidth - 2,
              "Status text must fit beside battery icon");

enum class Mode : uint8_t { Ui, Bridge, FlashBridge, Recovery, WifiBridge };

Mode mode = Mode::Ui;
UiModel uiModel;
U184Client u184;
M5Canvas uiCanvas(&M5.Display);
DeviceSettings deviceSettings;
WifiPhoneBridge wifiPhoneBridge;
DisplaySleepController displaySleep;
bool displayDirty = true;
bool aHoldFired = false;
bool bHoldFired = false;
bool recoveryBootHoldFired = false;
DualButtonBridgeGesture dualButtonBridgeGesture;
uint32_t lastDebugReportMs = 0;
uint32_t lastStatusBarRefreshMs = 0;
uint32_t lastNodeRefreshMs = 0;
uint32_t lastBScrollMs = 0;
uint32_t lastIncomingAlertMs = 0;
uint32_t lastQueuedAlertId = 0;
uint32_t lastDeliveredAlertId = 0;
uint32_t lastNodeRevision = 0;
bool lastReadyState = false;
uint8_t unreadMessages = 0;
char debugCommand[20] = {};
uint8_t debugCommandLength = 0;
uint32_t flashBridgeLastUsbByteMs = 0;

constexpr const char *kSettingsNamespace = "sticksetup";

DeviceSetting selectedDeviceSetting()
{
    return static_cast<DeviceSetting>(uiModel.setupIndex());
}

uint32_t currentWallClockEpoch()
{
    const time_t wallClock = time(nullptr);
    return wallClock > 0 ? static_cast<uint32_t>(wallClock) : 0;
}

void applyDeviceSettings()
{
    M5.Display.setBrightness(displayBrightness(displaySleep.effectiveBrightnessPercent(deviceSettings.brightnessPercent)));
    M5.Speaker.setVolume(deviceSettings.notificationVolume);
    if (!deviceSettings.ringEnabled) {
        M5.Speaker.stop(0);
    }
}

void loadDeviceSettings()
{
    Preferences preferences;
    if (!preferences.begin(kSettingsNamespace, true)) {
        applyDeviceSettings();
        return;
    }
    DeviceSettings stored;
    stored.brightnessPercent = preferences.getUChar("bright", stored.brightnessPercent);
    stored.ringEnabled = preferences.getBool("ring", stored.ringEnabled);
    stored.notificationVolume = preferences.getUChar("vol", stored.notificationVolume);
    stored.sendTone = static_cast<RingTone>(preferences.getUChar("send", static_cast<uint8_t>(stored.sendTone)));
    stored.receiveTone = static_cast<RingTone>(preferences.getUChar("recv", static_cast<uint8_t>(stored.receiveTone)));
    preferences.end();
    deviceSettings = normalizedDeviceSettings(stored);
    applyDeviceSettings();
}

void saveDeviceSettings()
{
    Preferences preferences;
    if (!preferences.begin(kSettingsNamespace, false)) {
        return;
    }
    preferences.putUChar("bright", deviceSettings.brightnessPercent);
    preferences.putBool("ring", deviceSettings.ringEnabled);
    preferences.putUChar("vol", deviceSettings.notificationVolume);
    preferences.putUChar("send", static_cast<uint8_t>(deviceSettings.sendTone));
    preferences.putUChar("recv", static_cast<uint8_t>(deviceSettings.receiveTone));
    preferences.end();
}

void textWithin(int16_t x, int16_t y, const char *value, uint16_t color, uint8_t size, int16_t right,
                bool emphasized = false)
{
    if (value == nullptr || right <= x) {
        return;
    }
    uiCanvas.setFont(emphasized ? &fonts::Font8x8C64 : &fonts::Font0);
    uiCanvas.setTextSize(size);
    uiCanvas.setTextColor(color);
    const size_t sourceLength = strlen(value);
    size_t length = sourceLength < 63 ? sourceLength : 63;
    bool shortened = length != sourceLength;
    char bounded[64] = {};
    while (length != 0) {
        memcpy(bounded, value, length);
        bounded[length] = '\0';
        if (shortened) {
            if (length > 2) {
                bounded[length - 2] = '.';
                bounded[length - 1] = '.';
            } else {
                bounded[length - 1] = '.';
            }
        }
        if (uiCanvas.textWidth(bounded) <= right - x) {
            break;
        }
        --length;
        shortened = true;
    }
    if (length == 0) {
        return;
    }
    uiCanvas.setCursor(x, y);
    uiCanvas.print(bounded);
}

void text(int16_t x, int16_t y, const char *value, uint16_t color = TFT_WHITE, uint8_t size = 1)
{
    textWithin(x, y, value, color, size, uiCanvas.width() - 4);
}

void line(int16_t y, uint16_t color = TFT_DARKGREY)
{
    uiCanvas.drawFastHLine(0, y, uiCanvas.width(), color);
}

void clippedText(int16_t x, int16_t y, const char *value, uint16_t color, uint8_t size, uint8_t characters)
{
    char clipped[32] = {};
    const char *source = value == nullptr ? "" : value;
    const size_t sourceLength = strlen(source);
    const size_t requestedLength = characters < sizeof(clipped) - 1 ? characters : sizeof(clipped) - 1;
    const size_t length = sourceLength > requestedLength ? requestedLength : sourceLength;
    memcpy(clipped, source, length);
    if (sourceLength > requestedLength && requestedLength > 1) {
        clipped[length - 1] = '.';
    }
    text(x, y, clipped, color, size);
}

void wrappedText(int16_t x, int16_t y, const char *value, uint16_t color, uint8_t size, uint8_t lines,
                 bool emphasized = false)
{
    const uint8_t charsPerLine = emphasized ? 15 : (size == 1 ? 20 : 10);
    const uint8_t lineHeight = size == 1 ? 10 : 17;
    const char *cursor = value == nullptr ? "" : value;
    for (uint8_t row = 0; row < lines && *cursor; ++row) {
        char chunk[22] = {};
        const size_t remaining = strlen(cursor);
        const size_t count = remaining > charsPerLine ? charsPerLine : remaining;
        memcpy(chunk, cursor, count);
        chunk[count] = '\0';
        textWithin(x, y + row * lineHeight, chunk, color, size, uiCanvas.width() - 7, emphasized);
        cursor += count;
    }
}

bool selectedTarget(uint32_t &target, char *name, size_t nameSize, bool &active)
{
    return u184.targetAt(uiModel.targetIndex(), target, name, nameSize, active, millis());
}

void describeMessageActor(const MessageRecord &message, char *name, size_t nameSize)
{
    if (name == nullptr || nameSize == 0) {
        return;
    }
    if (message.outgoing && message.target == MessageStore::kPrimaryTarget) {
        snprintf(name, nameSize, "%s", "ME");
        return;
    }
    char nodeName[37] = {};
    u184.nodeDisplayName(message.peer, nodeName, sizeof(nodeName));
    snprintf(name, nameSize, "%s %s", message.outgoing ? "TO" : "FROM", nodeName);
}

void syncUiModel(uint32_t now)
{
    uiModel.setTargetCount(u184.targetCount(now));
    uiModel.setNodeCount(u184.visibleNodeCount(now));
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    if (selectedTarget(target, name, sizeof(name), active)) {
        uiModel.setSelectedMessageCount(u184.messageCountForTarget(target));
    }
}

void playNotificationTone(NotificationTone tone)
{
    if (!deviceSettings.ringEnabled) {
        return;
    }
    const RingTone selectedTone = tone == NotificationTone::IncomingMessage ? deviceSettings.receiveTone : deviceSettings.sendTone;
    const ToneSequence &sequence = notificationTone(tone, selectedTone);
    for (uint8_t index = 0; index < sequence.noteCount; ++index) {
        const ToneNote &note = sequence.notes[index];
        M5.Speaker.tone(note.frequencyHz, note.durationMs, 0, index == 0);
    }
}

void adjustSelectedDeviceSetting()
{
    const DeviceSetting setting = selectedDeviceSetting();
    if (!adjustDeviceSetting(deviceSettings, setting)) {
        return;
    }
    applyDeviceSettings();
    saveDeviceSettings();
    if (deviceSettings.ringEnabled && setting == DeviceSetting::SendTone) {
        playNotificationTone(NotificationTone::MessageQueued);
    } else if (deviceSettings.ringEnabled && setting == DeviceSetting::ReceiveTone) {
        playNotificationTone(NotificationTone::IncomingMessage);
    } else if (deviceSettings.ringEnabled && setting == DeviceSetting::NotificationVolume) {
        playNotificationTone(NotificationTone::MessageQueued);
    }
}

const char *linkState()
{
    if (mode == Mode::Bridge || mode == Mode::FlashBridge) {
        return "RAW";
    }
    if (mode == Mode::Recovery) {
        return "REC";
    }
    if (mode == Mode::WifiBridge) {
        return "TCP";
    }
    return u184.ready() ? "OK" : "..";
}

void drawBell(int16_t x, int16_t y, bool hasUnread)
{
    const uint16_t color = hasUnread ? TFT_YELLOW : TFT_DARKGREY;
    uiCanvas.fillRoundRect(x + 2, y + 2, 7, 7, 3, color);
    uiCanvas.drawFastHLine(x + 1, y + 9, 10, color);
    uiCanvas.fillCircle(x + 6, y + 11, 1, color);
}

void drawBattery(int16_t x, int16_t y, int32_t percentage)
{
    const int32_t clamped = percentage < 0 ? 0 : (percentage > 100 ? 100 : percentage);
    const uint16_t color = clamped <= 15 ? TFT_RED : (clamped <= 35 ? TFT_YELLOW : TFT_GREEN);
    uiCanvas.drawRoundRect(x, y, 18, 10, 2, TFT_WHITE);
    uiCanvas.fillRect(x + 18, y + 3, 2, 4, TFT_WHITE);
    const int16_t fillWidth = static_cast<int16_t>((14 * clamped + 99) / 100);
    if (fillWidth > 0) {
        uiCanvas.fillRoundRect(x + 2, y + 2, fillWidth, 6, 1, color);
    }
}

void drawStatusBar()
{
    uiCanvas.fillRect(0, 0, uiCanvas.width(), kStatusBarHeight, TFT_DARKCYAN);
    drawBell(1, 0, unreadMessages != 0);
    const int32_t battery = M5.Power.getBatteryLevel();
    char value[16] = {};
    snprintf(value, sizeof(value), "%u/%u %s", static_cast<unsigned>(u184.activeNodeCount(millis())),
             static_cast<unsigned>(u184.knownRemoteNodeCount()), linkState());
    textWithin(kStatusTextX, 2, value, TFT_WHITE, 1, uiCanvas.width() - kBatteryWidth - 2);
    drawBattery(uiCanvas.width() - kBatteryWidth, 2, battery);
    line(kStatusBarHeight - 1, TFT_CYAN);
}

void drawFooter(const char *left, const char *right)
{
    const int16_t bottom = uiCanvas.height() - 25;
    uiCanvas.fillRect(0, bottom, uiCanvas.width(), 25, TFT_DARKGREY);
    text(3, bottom + 3, left, TFT_WHITE, 1);
    text(3, bottom + 13, right, TFT_CYAN, 1);
}

void drawChatList()
{
    const uint32_t now = millis();
    const uint8_t count = u184.targetCount(now);
    const uint8_t selected = uiModel.targetIndex();
    const uint8_t first = firstVisibleIndex(selected, count, kChatRows);

    char title[32] = {};
    snprintf(title, sizeof(title), "CHATS  %u/%u", static_cast<unsigned>(selected + 1), static_cast<unsigned>(count));
    text(4, 28, title, TFT_CYAN, 1);
    text(95, 28, "MESH", TFT_MAGENTA, 1);
    line(42);

    for (uint8_t row = 0; row < kChatRows && first + row < count; ++row) {
        const uint8_t index = first + row;
        const int16_t y = 49 + row * 40;
        uint32_t target = MessageStore::kPrimaryTarget;
        char name[37] = {};
        bool active = false;
        if (!u184.targetAt(index, target, name, sizeof(name), active, now)) {
            continue;
        }
        const bool focused = index == selected;
        if (focused) {
            uiCanvas.fillRoundRect(2, y - 3, uiCanvas.width() - 4, 36, 3, kFocusedRowColor);
        }
        char rowTitle[30] = {};
        snprintf(rowTitle, sizeof(rowTitle), "%c %s", index == 0 ? '#' : '*', name);
        clippedText(6, y, rowTitle, focused ? TFT_WHITE : TFT_LIGHTGREY, 1, 20);
        const MessageRecord *latest = u184.messageForTarget(target, 0);
        if (latest == nullptr) {
            text(6, y + 12, "No messages", TFT_DARKGREY, 1);
        } else {
            char actor[48] = {};
            describeMessageActor(*latest, actor, sizeof(actor));
            char preview[64] = {};
            snprintf(preview, sizeof(preview), "%s: %s", actor, latest->text);
            clippedText(6, y + 12, preview, latest->outgoing ? TFT_CYAN : TFT_GREEN, 1, 20);
        }
        char state[31] = {};
        char age[8] = {};
        if (index != 0) {
            const U184Node *node = u184.targetNodeAt(index, now);
            if (node != nullptr) {
                describeU184RelativeAge(node->lastHeard, node->lastLivePacketMs, now,
                                        currentWallClockEpoch(), age, sizeof(age));
            }
        }
        snprintf(state, sizeof(state), "%s %s  %u text%s", index == 0 ? "PRIMARY" : (u184.targetIsFavorite(index, now) ? "FAVORITE" : "ACTIVE"),
                 index == 0 ? "" : age, static_cast<unsigned>(u184.messageCountForTarget(target)),
                 u184.messageCountForTarget(target) == 1 ? "" : "s");
        clippedText(6, y + 24, state, focused ? TFT_YELLOW : TFT_DARKGREY, 1, 20);
    }
    drawFooter("A OPEN  B SCROLL", "A hold BACK / B FAST");
}

void drawRootChats()
{
    const uint32_t now = millis();
    const MessageRecord *latest = u184.newestMessage();
    text(4, 29, "CHATS", TFT_CYAN, 2);
    text(4, 52, "Primary + fav/active", TFT_LIGHTGREY, 1);
    line(66);
    if (latest == nullptr) {
        text(6, 84, "No messages yet", TFT_YELLOW, 1);
    } else {
        char sender[48] = {};
        describeMessageActor(*latest, sender, sizeof(sender));
        text(6, 80, sender, latest->outgoing ? TFT_CYAN : TFT_GREEN, 1);
        wrappedText(6, 94, latest->text, TFT_WHITE, 1, 3);
    }
    char summary[29] = {};
    snprintf(summary, sizeof(summary), "%u chats  %u active <1h", static_cast<unsigned>(u184.targetCount(now)),
             static_cast<unsigned>(u184.activeNodeCount(now)));
    text(6, 157, summary, TFT_LIGHTGREY, 1);
    text(6, 176, "B opens scrollable chat list", TFT_DARKGREY, 1);
    drawFooter("A TAB", "B CHATS / A+B USB");
}

void drawRootMesh()
{
    const uint32_t now = millis();
    text(4, 29, "MESH", TFT_CYAN, 2);
    line(52);
    text(6, 57, u184.ready() ? "NODES  B opens filtered list" : "U184 CONNECTING", u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    const uint8_t visibleCount = u184.visibleNodeCount(now);
    const uint8_t previewCount = visibleCount > 4 ? 4 : visibleCount;
    for (uint8_t i = 0; i < previewCount; ++i) {
        const U184Node *node = u184.visibleNode(i, now);
        if (node == nullptr) {
            continue;
        }
        char row[31] = {};
        snprintf(row, sizeof(row), "%c %s", node->isMine ? '@' : (node->favorite ? 'F' : '*'), node->longName);
        clippedText(7, 73 + i * 26, row, node->favorite ? TFT_ORANGE : TFT_WHITE, 1, 20);
        if (i + 1 < previewCount) {
            line(88 + i * 26, TFT_DARKGREY);
        }
    }
    if (previewCount == 0) {
        text(7, 84, "Waiting for discovered nodes", TFT_DARKGREY, 1);
    }
    drawFooter("A TAB", "B NODE LIST");
}

const char *roleName(meshtastic_Config_DeviceConfig_Role role)
{
    switch (role) {
    case meshtastic_Config_DeviceConfig_Role_CLIENT:
        return "Client";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_MUTE:
        return "Client mute";
    case meshtastic_Config_DeviceConfig_Role_ROUTER:
        return "Router";
    case meshtastic_Config_DeviceConfig_Role_ROUTER_CLIENT:
        return "Router client";
    case meshtastic_Config_DeviceConfig_Role_REPEATER:
        return "Repeater";
    case meshtastic_Config_DeviceConfig_Role_TRACKER:
        return "Tracker";
    case meshtastic_Config_DeviceConfig_Role_SENSOR:
        return "Sensor";
    case meshtastic_Config_DeviceConfig_Role_TAK:
        return "TAK";
    case meshtastic_Config_DeviceConfig_Role_CLIENT_HIDDEN:
        return "Hidden client";
    case meshtastic_Config_DeviceConfig_Role_LOST_AND_FOUND:
        return "Lost and found";
    case meshtastic_Config_DeviceConfig_Role_TAK_TRACKER:
        return "TAK tracker";
    case meshtastic_Config_DeviceConfig_Role_ROUTER_LATE:
        return "Router late";
    default:
        return "Unknown role";
    }
}

void hardwareName(meshtastic_HardwareModel hardware, char *output, size_t outputSize)
{
    const char *name = nullptr;
    switch (hardware) {
    case meshtastic_HardwareModel_RAK3172:
        name = "RAK3172";
        break;
    case meshtastic_HardwareModel_M5STACK:
        name = "M5Stack";
        break;
    case meshtastic_HardwareModel_M5STACK_CORES3:
        name = "M5 CoreS3";
        break;
    default:
        break;
    }
    if (name == nullptr) {
        snprintf(output, outputSize, "HW #%u", static_cast<unsigned>(hardware));
    } else {
        snprintf(output, outputSize, "%s", name);
    }
}

void drawNodeList()
{
    const uint32_t now = millis();
    const uint8_t count = u184.visibleNodeCount(now);
    const uint8_t selected = uiModel.nodeIndex();
    const uint8_t first = firstVisibleIndex(selected, count, kChatRows);

    char title[22] = {};
    snprintf(title, sizeof(title), "NODES %u  FAV %u", static_cast<unsigned>(u184.visibleRemoteNodeCount(now)),
             static_cast<unsigned>(u184.favoriteNodes().count()));
    text(4, 28, title, TFT_CYAN, 1);
    text(4, 40, "FAV + ACTIVE <1H", TFT_DARKGREY, 1);
    line(51);

    if (count == 0) {
        text(7, 72, "No nodes received yet", TFT_YELLOW, 1);
    }
    for (uint8_t row = 0; row < kChatRows && first + row < count; ++row) {
        const uint8_t index = first + row;
        const U184Node *node = u184.visibleNode(index, now);
        if (node == nullptr) {
            continue;
        }
        const int16_t y = 57 + row * 39;
        const bool focused = index == selected;
        if (focused) {
            uiCanvas.fillRoundRect(2, y - 3, uiCanvas.width() - 4, 36, 3, kFocusedRowColor);
        }
        char titleLine[30] = {};
        snprintf(titleLine, sizeof(titleLine), "%c %s", node->isMine ? '@' : (node->favorite ? 'F' : '*'), node->longName);
        const uint16_t titleColor = focused ? TFT_WHITE : (node->favorite ? TFT_ORANGE : TFT_LIGHTGREY);
        clippedText(6, y, titleLine, titleColor, 1, 20);
        char hardware[18] = {};
        hardwareName(node->hardwareModel, hardware, sizeof(hardware));
        char detail[31] = {};
        snprintf(detail, sizeof(detail), "%s  %s", hardware, roleName(node->role));
        clippedText(6, y + 12, detail, focused ? TFT_CYAN : TFT_DARKGREY, 1, 20);
        char state[28] = {};
        if (node->isMine) {
            snprintf(state, sizeof(state), "THIS U184");
        } else if (node->favorite && !u184.isNodeActive(*node, now)) {
            snprintf(state, sizeof(state), "FAVORITE OFFLINE");
        } else {
            char age[8] = {};
            describeU184RelativeAge(node->lastHeard, node->lastLivePacketMs, now, currentWallClockEpoch(), age,
                                    sizeof(age));
            snprintf(state, sizeof(state), "%s %s", node->favorite ? "FAVORITE" : "DISCOVERED NODE", age);
        }
        text(6, y + 24, state, focused ? TFT_YELLOW : TFT_DARKGREY, 1);
    }
    drawFooter("A INFO  B SCROLL", "A hold BACK / B FAST");
}

void drawNodeDetails()
{
    const U184Node *node = u184.visibleNode(uiModel.nodeIndex(), millis());
    if (node == nullptr) {
        text(4, 29, "NODE INFO", TFT_CYAN, 2);
        text(6, 67, "No selected node", TFT_YELLOW, 1);
        drawFooter("A TAB", "A hold BACK");
        return;
    }

    char hardware[20] = {};
    hardwareName(node->hardwareModel, hardware, sizeof(hardware));
    text(4, 28, "NODE INFO", TFT_CYAN, 1);
    clippedText(4, 40, node->longName, TFT_WHITE, 1, 20);
    line(51);
    const bool active = u184.isNodeActive(*node, millis());
    text(5, 58, node->isMine ? "THIS U184" : (node->favorite ? "FAVORITE NODE" : "REMOTE NODE"), TFT_LIGHTGREY, 1);
    char type[31] = {};
    snprintf(type, sizeof(type), "%s / %s", hardware, roleName(node->role));
    clippedText(5, 72, type, TFT_WHITE, 1, 20);
    char link[31] = {};
    snprintf(link, sizeof(link), "%s  %s", node->viaMqtt ? "MQTT" : "LoRa",
             node->hasHopsAway ? "hop count known" : "hop count unknown");
    clippedText(5, 86, link, TFT_LIGHTGREY, 1, 20);
    if (node->hasHopsAway) {
        char hops[22] = {};
        snprintf(hops, sizeof(hops), "Hops: %u", static_cast<unsigned>(node->hopsAway));
        text(5, 100, hops, TFT_LIGHTGREY, 1);
    }
    text(5, 114, node->isMine ? "This U184" : (active ? "Active within 1h" : "Favorite offline"),
         node->isMine ? TFT_LIGHTGREY : (active ? TFT_GREEN : TFT_ORANGE), 1);
    char lastHeard[24] = {};
    describeU184LastSeen(node->lastHeard, node->lastLivePacketMs, millis(), currentWallClockEpoch(), lastHeard,
                         sizeof(lastHeard));
    text(5, 128, lastHeard, TFT_DARKGREY, 1);
    if (node->hasPosition) {
        char position[31] = {};
        snprintf(position, sizeof(position), "Pos %.4f, %.4f", static_cast<double>(node->latitudeI) / 10000000.0,
                 static_cast<double>(node->longitudeI) / 10000000.0);
        clippedText(5, 142, position, TFT_WHITE, 1, 21);
    } else {
        text(5, 142, "Position: unavailable", TFT_DARKGREY, 1);
    }
    const float distanceKm = u184.distanceToMineKm(node->nodeNum);
    if (distanceKm >= 0.0f) {
        char distance[26] = {};
        snprintf(distance, sizeof(distance), "Distance: %.1f km", static_cast<double>(distanceKm));
        text(5, 156, distance, TFT_WHITE, 1);
    } else {
        text(5, 156, "Distance: no local fix", TFT_DARKGREY, 1);
    }
    char messageCount[25] = {};
    snprintf(messageCount, sizeof(messageCount), "Messages: %u", static_cast<unsigned>(u184.messageCountForTarget(node->nodeNum)));
    text(5, 170, messageCount, TFT_LIGHTGREY, 1);
    drawFooter(node->isMine ? "A PRIMARY CHAT" : "A OPEN CHAT",
               node->isMine ? "A hold BACK" : (node->favorite ? "A hold BACK / B UNFAV" : "A hold BACK / B FAV"));
}

void drawMessageBubble(int16_t y, const MessageRecord &message)
{
    const uint16_t fill = message.outgoing ? kOutgoingBubbleColor : kIncomingBubbleColor;
    const uint16_t sender = message.outgoing ? TFT_CYAN : TFT_GREEN;
    uiCanvas.fillRoundRect(3, y, uiCanvas.width() - 6, 43, 3, fill);
    char title[48] = {};
    describeMessageActor(message, title, sizeof(title));
    text(7, y + 4, title, sender, 1);
    wrappedText(7, y + 16, message.text, TFT_WHITE, 1, 2, true);
}

void drawConversation()
{
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    selectedTarget(target, name, sizeof(name), active);
    const uint8_t count = u184.messageCountForTarget(target);
    char title[30] = {};
    snprintf(title, sizeof(title), "%s  %u text%s", name, static_cast<unsigned>(count), count == 1 ? "" : "s");
    clippedText(4, 28, title, TFT_CYAN, 1, 20);
    text(4, 40, "LATEST FIRST", TFT_DARKGREY, 1);
    line(51);
    if (count == 0) {
        text(8, 72, "No messages yet.", TFT_YELLOW, 1);
        text(8, 87, "Press A to reply.", TFT_WHITE, 1);
    } else {
        for (uint8_t row = 0; row < kTranscriptRows; ++row) {
            uint8_t index = 0;
            if (transcriptIndexForRow(uiModel.messageIndex(), row, count, index)) {
                const MessageRecord *message = u184.messageForTarget(target, index);
                if (message != nullptr) {
                drawMessageBubble(58 + row * 49, *message);
                }
            }
        }
    }
    drawFooter("A REPLY  B SCROLL", "A hold BACK / B FAST");
}

void drawReplyComposer()
{
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    selectedTarget(target, name, sizeof(name), active);
    char title[31] = {};
    snprintf(title, sizeof(title), "REPLY  %s", name);
    clippedText(4, 28, title, TFT_CYAN, 1, 20);
    text(4, 40, "SELECT CANNED TEXT", TFT_DARKGREY, 1);
    line(51);
    const uint8_t templateCount = quickReplyCount();
    const uint8_t first = firstVisibleIndex(uiModel.templateIndex(), templateCount, kTemplateRows);
    for (uint8_t rowIndex = 0; rowIndex < kTemplateRows && first + rowIndex < templateCount; ++rowIndex) {
        const uint8_t i = first + rowIndex;
        const int16_t y = 57 + rowIndex * 23;
        const bool selected = i == uiModel.templateIndex();
        if (selected) {
            uiCanvas.fillRoundRect(3, y - 2, uiCanvas.width() - 6, 18, 3, kFocusedRowColor);
        }
        char row[26] = {};
        snprintf(row, sizeof(row), "%c %s", selected ? '>' : ' ', quickReplyAt(i));
        text(7, y, row, selected ? TFT_GREEN : TFT_WHITE, 1);
    }
    drawFooter("A SEND  B NEXT", "A hold BACK / B FAST");
}

void drawRadio()
{
    text(4, 29, "U184 RADIO", TFT_CYAN, 1);
    line(43);
    if (!u184.configKnown()) {
        text(4, 59, "Waiting for U184 config", TFT_YELLOW, 1);
        text(4, 113, "Configure: USB bridge", TFT_LIGHTGREY, 1);
        text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
        drawFooter("A TAB  B SETUP", "U184 owns radio config");
        return;
    }

    const auto &lora = u184.lora();
    char value[30] = {};
    snprintf(value, sizeof(value), "R%u CH%u  %.3f MHz", static_cast<unsigned>(lora.region),
             static_cast<unsigned>(lora.channel_num), static_cast<double>(lora.override_frequency));
    text(4, 59, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "%d dBm  preset %u", static_cast<int>(lora.tx_power),
             static_cast<unsigned>(lora.modem_preset));
    text(4, 74, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "RX %s  HOPS %u", lora.sx126x_rx_boosted_gain ? "BOOST" : "NORMAL",
             static_cast<unsigned>(lora.hop_limit));
    text(4, 89, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "PRIMARY %s", u184.primaryChannelName());
    clippedText(4, 113, value, TFT_GREEN, 1, 20);
    text(4, 128, "Change: WiFi bridge/USB", TFT_LIGHTGREY, 1);
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A TAB  B SETUP", "U184 owns radio config");
}

void drawRootWifi()
{
    const WifiPhoneBridgeConfig config = wifiPhoneBridgeConfig();
    text(4, 29, "WI-FI", TFT_CYAN, 2);
    text(4, 52, "IPHONE TCP BRIDGE", TFT_LIGHTGREY, 1);
    line(66);
    text(6, 80, "AP OFF", TFT_YELLOW, 1);
    char value[30] = {};
    snprintf(value, sizeof(value), "SSID %s", config.ssid);
    text(6, 98, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "PASS %s", config.password);
    text(6, 114, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "TCP %u.%u.%u.%u:%u", static_cast<unsigned>(config.ip[0]),
             static_cast<unsigned>(config.ip[1]), static_cast<unsigned>(config.ip[2]),
             static_cast<unsigned>(config.ip[3]), static_cast<unsigned>(config.port));
    text(6, 130, value, TFT_WHITE, 1);
    text(6, 157, "Known password: nearby", TFT_ORANGE, 1);
    text(6, 176, "B opens WiFi menu", TFT_DARKGREY, 1);
    drawFooter("A TAB", "B WIFI MENU");
}

void drawSetupRow(int16_t y, uint8_t index, const char *label, const char *value)
{
    const bool selected = uiModel.setupIndex() == index;
    if (selected) {
        uiCanvas.fillRoundRect(3, y - 3, uiCanvas.width() - 6, 21, 3, kFocusedRowColor);
    }
    char row[27] = {};
    snprintf(row, sizeof(row), "%c %s  %s", selected ? '>' : ' ', label, value);
    textWithin(7, y, row, selected ? TFT_GREEN : TFT_WHITE, 1, uiCanvas.width() - 5, selected);
}

void drawSetup()
{
    text(4, 28, "SETUP", TFT_CYAN, 2);
    text(4, 45, "DISPLAY + ALERTS", TFT_DARKGREY, 1);
    line(52);

    char brightness[8] = {};
    snprintf(brightness, sizeof(brightness), "%u%%", static_cast<unsigned>(deviceSettings.brightnessPercent));
    drawSetupRow(60, 0, "BRIGHT", brightness);
    drawSetupRow(85, 1, "RING", deviceSettings.ringEnabled ? "ON" : "OFF");
    drawSetupRow(110, 2, "VOLUME", notificationVolumeName(deviceSettings.notificationVolume));
    drawSetupRow(135, 3, "SEND", ringToneName(deviceSettings.sendTone));
    drawSetupRow(160, 4, "RECV", ringToneName(deviceSettings.receiveTone));

    text(7, 184, "Dim 10s, off 5s later", TFT_DARKGREY, 1);
    text(7, 197, "First press wakes only", TFT_DARKGREY, 1);
    drawFooter("A CHANGE  B NEXT", "Tone: A change plays it");
}

void drawWifiMenu()
{
    text(4, 28, "WI-FI", TFT_CYAN, 2);
    text(4, 45, "IPHONE TCP", TFT_DARKGREY, 1);
    line(52);

    const bool startSelected = uiModel.wifiMenuIndex() == 0;
    if (startSelected) {
        uiCanvas.fillRoundRect(3, 59, uiCanvas.width() - 6, 21, 3, kFocusedRowColor);
    }
    text(7, 63, startSelected ? "> START IPHONE BRIDGE" : "  START IPHONE BRIDGE",
         startSelected ? TFT_GREEN : TFT_WHITE, 1);
    const bool backSelected = uiModel.wifiMenuIndex() == 1;
    if (backSelected) {
        uiCanvas.fillRoundRect(3, 87, uiCanvas.width() - 6, 21, 3, kFocusedRowColor);
    }
    text(7, 91, backSelected ? "> BACK" : "  BACK", backSelected ? TFT_GREEN : TFT_WHITE, 1);

    const WifiPhoneBridgeConfig config = wifiPhoneBridgeConfig();
    char value[30] = {};
    snprintf(value, sizeof(value), "AP %s", config.ssid);
    text(7, 124, value, TFT_LIGHTGREY, 1);
    snprintf(value, sizeof(value), "PASS %s", config.password);
    text(7, 140, value, TFT_LIGHTGREY, 1);
    text(7, 170, "Phone controls U184", TFT_ORANGE, 1);
    drawFooter("A SELECT  B NEXT", "A hold BACK");
}

void drawBridge()
{
    text(4, 30, "USB BRIDGE", TFT_GREEN, 2);
    line(52);
    text(4, 67, "Mac USB <-> U184 UART", TFT_WHITE, 1);
    text(4, 84, "Web / CLI config", TFT_WHITE, 1);
    text(4, 116, "Close client first.", TFT_ORANGE, 1);
    text(4, 132, mode == Mode::FlashBridge ? "Auto-return after flash" : "Hold A: chat UI", TFT_YELLOW, 1);
    drawFooter("RAW UART ACTIVE", "A hold UI / A+B 3s REC");
}

void drawWifiBridge()
{
    const WifiPhoneBridgeConfig config = wifiPhoneBridgeConfig();
    text(4, 30, "WIFI TCP", TFT_GREEN, 2);
    line(52);
    char value[30] = {};
    snprintf(value, sizeof(value), "SSID %s", config.ssid);
    text(4, 67, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "PASS %s", config.password);
    text(4, 83, value, TFT_WHITE, 1);
    snprintf(value, sizeof(value), "%u.%u.%u.%u:%u", static_cast<unsigned>(config.ip[0]),
             static_cast<unsigned>(config.ip[1]), static_cast<unsigned>(config.ip[2]),
             static_cast<unsigned>(config.ip[3]), static_cast<unsigned>(config.port));
    text(4, 99, value, TFT_CYAN, 1);
    text(4, 122, wifiPhoneBridge.clientConnected() ? "IPHONE CONNECTED" : "WAITING FOR IPHONE",
         wifiPhoneBridge.clientConnected() ? TFT_GREEN : TFT_YELLOW, 1);
    text(4, 140, "Manual TCP in app", TFT_LIGHTGREY, 1);
    text(4, 156, "U184 owned by phone", TFT_ORANGE, 1);
    drawFooter("A hold STOP", "A+B USB / A+B 3s REC");
}

void drawRecovery()
{
    text(4, 30, "RUI REC", TFT_ORANGE, 2);
    line(52);
    text(4, 67, "Raw bridge. No bytes", TFT_WHITE, 1);
    text(4, 83, "sent automatically.", TFT_WHITE, 1);
    text(4, 112, "B hold 4s: AT+BOOT", TFT_ORANGE, 1);
    text(4, 128, "Only stock RUI app.", TFT_YELLOW, 1);
    text(4, 145, "Meshtastic: no RUI", TFT_YELLOW, 1);
    drawFooter("A TAP USB BRIDGE", "A+B 3s entered here");
}

void drawUi()
{
    uiCanvas.fillScreen(TFT_BLACK);
    drawStatusBar();
    if (mode == Mode::Bridge || mode == Mode::FlashBridge) {
        drawBridge();
    } else if (mode == Mode::Recovery) {
        drawRecovery();
    } else if (mode == Mode::WifiBridge) {
        drawWifiBridge();
    } else if (uiModel.level() == UiLevel::ChatList) {
        drawChatList();
    } else if (uiModel.level() == UiLevel::Conversation) {
        drawConversation();
    } else if (uiModel.level() == UiLevel::ReplyComposer) {
        drawReplyComposer();
    } else if (uiModel.level() == UiLevel::NodeList) {
        drawNodeList();
    } else if (uiModel.level() == UiLevel::NodeDetails) {
        drawNodeDetails();
    } else if (uiModel.level() == UiLevel::Setup) {
        drawSetup();
    } else if (uiModel.level() == UiLevel::WifiMenu) {
        drawWifiMenu();
    } else {
        switch (uiModel.page()) {
        case UiPage::Chats:
            drawRootChats();
            break;
        case UiPage::Mesh:
            drawRootMesh();
            break;
        case UiPage::Radio:
            drawRadio();
            break;
        case UiPage::Wifi:
            drawRootWifi();
            break;
        }
    }
    uiCanvas.pushSprite(0, 0);
    displayDirty = false;
}

void enterUiMode()
{
    wifiPhoneBridge.stop();
    mode = Mode::Ui;
    lastReadyState = false;
    lastNodeRevision = 0;
    u184.begin(kU184RxPin, kU184TxPin, kU184Baud);
    displayDirty = true;
}

void enterRawBridge(Mode nextMode)
{
    wifiPhoneBridge.stop();
    mode = nextMode;
    Serial1.begin(kU184Baud, SERIAL_8N1, kU184RxPin, kU184TxPin);
    flashBridgeLastUsbByteMs = millis();
    displayDirty = true;
}

void enterWifiBridge()
{
    // Stop standalone PhoneAPI before exposing U184 to an iPhone. Restarting
    // the UART also discards incomplete standalone frames before raw relay.
    Serial1.end();
    Serial1.begin(kU184Baud, SERIAL_8N1, kU184RxPin, kU184TxPin);
    while (Serial1.available()) {
        Serial1.read();
    }
    if (!wifiPhoneBridge.start()) {
        Serial.println("[HOST] WIFI_BRIDGE_START_FAILED");
        Serial.flush();
        enterUiMode();
        return;
    }
    mode = Mode::WifiBridge;
    Serial.println("[HOST] WIFI_BRIDGE_READY");
    Serial.flush();
    displayDirty = true;
}

void enterRawBridgeFromDebug(Mode nextMode)
{
    // Clear completed command because raw mode returns before pollDebugCommand
    // reaches its common cleanup path.
    debugCommandLength = 0;
    Serial.println("[HOST] RAW_BRIDGE_READY");
    Serial.flush();
    enterRawBridge(nextMode);
}

void powerCycleU184()
{
    const U184PowerCycleTiming timing = u184PowerCycleTiming();
    Serial1.end();
    if (timing.isolateUart) {
        pinMode(kU184RxPin, INPUT);
        pinMode(kU184TxPin, INPUT);
    }
    M5.Power.setExtOutput(false);
    delay(timing.powerOffMs);
    M5.Power.setExtOutput(true);
    delay(timing.powerOnMs);
    enterUiMode();
}

void pumpBridge()
{
    // Firmware flashing carries arbitrary binary data.  Raw bridge must not
    // reserve, inspect, delay, or delete any byte from either direction.
    uint8_t outbound[kBridgeBurst] = {};
    size_t outboundSize = 0;
    while (Serial.available() && outboundSize < sizeof(outbound)) {
        outbound[outboundSize++] = static_cast<uint8_t>(Serial.read());
    }
    if (outboundSize != 0) {
        Serial1.write(outbound, outboundSize);
        flashBridgeLastUsbByteMs = millis();
    }

    uint8_t inbound[kBridgeBurst] = {};
    size_t inboundSize = 0;
    while (Serial1.available() && inboundSize < sizeof(inbound)) {
        inbound[inboundSize++] = static_cast<uint8_t>(Serial1.read());
    }
    if (inboundSize != 0) {
        Serial.write(inbound, inboundSize);
    }

    if (mode == Mode::FlashBridge &&
        static_cast<uint32_t>(millis() - flashBridgeLastUsbByteMs) >= kFlashBridgeIdleExitMs) {
        Serial.println("[HOST] UI_READY");
        Serial.flush();
        enterUiMode();
    }
}

void pumpWifiBridge()
{
    const bool phoneWasConnected = wifiPhoneBridge.clientConnected();
    if (!wifiPhoneBridge.loop(Serial1)) {
        Serial.println("[HOST] WIFI_BRIDGE_CLOSED");
        Serial.flush();
        enterUiMode();
    } else if (phoneWasConnected != wifiPhoneBridge.clientConnected()) {
        displayDirty = true;
    }
}

void execute(UiAction action)
{
    switch (action) {
    case UiAction::OpenChatList:
    case UiAction::OpenNodeList:
    case UiAction::OpenNodeDetails:
        break;
    case UiAction::ToggleFavorite: {
        const U184Node *node = u184.visibleNode(uiModel.nodeIndex(), millis());
        if (node != nullptr && u184.toggleFavorite(*node)) {
            syncUiModel(millis());
        }
        break;
    }
    case UiAction::OpenConversation: {
        // Mesh node detail opens a direct conversation for selected remote;
        // own-node detail intentionally maps to primary channel instead.
        if (uiModel.page() == UiPage::Mesh) {
            const uint32_t now = millis();
            const U184Node *node = u184.visibleNode(uiModel.nodeIndex(), now);
            uiModel.setTargetIndex(node != nullptr && !node->isMine ? u184.targetIndexForNode(node->nodeNum, now) : 0);
            syncUiModel(now);
        }
        unreadMessages = 0;
        break;
    }
    case UiAction::SendSelectedTemplate: {
        uint32_t target = MessageStore::kPrimaryTarget;
        char name[37] = {};
        bool active = false;
        if (selectedTarget(target, name, sizeof(name), active) &&
            u184.sendTextToTarget(quickReplyAt(uiModel.templateIndex()), target)) {
            uiModel.finishReply();
        }
        break;
    }
    case UiAction::AdjustSetupSetting:
        adjustSelectedDeviceSetting();
        break;
    case UiAction::ToggleWifiBridge:
        enterWifiBridge();
        return;
    case UiAction::OpenUsbBridge:
        enterRawBridge(Mode::Bridge);
        return;
    case UiAction::OpenReplyComposer:
    case UiAction::OpenSetup:
    case UiAction::OpenWifiMenu:
    case UiAction::None:
        break;
    }
    displayDirty = true;
}

void handleButtons()
{
    const uint32_t now = millis();
    const bool aActive = M5.BtnA.isPressed() || M5.BtnA.isHolding();
    const bool bActive = M5.BtnB.isPressed() || M5.BtnB.isHolding();
    const bool anyButtonActive = aActive || bActive;
    if (displaySleep.noteUserInput(anyButtonActive, now) == DisplaySleepAction::Wake) {
        applyDeviceSettings();
        displayDirty = true;
        return;
    }
    if (displaySleep.consumeWakeInput(anyButtonActive)) {
        return;
    }

    if (mode == Mode::Recovery) {
        if (bActive && !recoveryBootHoldFired && M5.BtnB.pressedFor(kRecoveryBootHoldMs)) {
            recoveryBootHoldFired = true;
            Serial1.print("AT+BOOT\r\n");
            displayDirty = true;
        }
        if (!bActive) {
            recoveryBootHoldFired = false;
        }
        if (M5.BtnA.wasClicked()) {
            enterRawBridge(Mode::Bridge);
        }
        return;
    }

    const DualButtonBridgeAction bridgeAction = dualButtonBridgeGesture.update(
        aActive && bActive, M5.BtnA.pressedFor(kRecoveryModeHoldMs) && M5.BtnB.pressedFor(kRecoveryModeHoldMs));
    if (bridgeAction == DualButtonBridgeAction::OpenRecoveryBridge) {
        enterRawBridge(Mode::Recovery);
        return;
    }
    if (bridgeAction == DualButtonBridgeAction::OpenUsbBridge) {
        aHoldFired = false;
        bHoldFired = false;
        enterRawBridge(Mode::Bridge);
        return;
    }

    if (aActive && !bActive && !aHoldFired && M5.BtnA.pressedFor(kHoldMs)) {
        aHoldFired = true;
        if (mode == Mode::Ui) {
            execute(uiModel.holdA());
        } else {
            enterUiMode();
        }
        return;
    }
    if (!aActive) {
        aHoldFired = false;
    }

    if (mode != Mode::Ui) {
        return;
    }

    const bool bHoldWasFired = bHoldFired;
    if (bActive && M5.BtnB.pressedFor(kHoldMs) && (!bHoldFired || static_cast<uint32_t>(now - lastBScrollMs) >= kFastScrollRepeatMs)) {
        bHoldFired = true;
        lastBScrollMs = now;
        execute(uiModel.fastScroll());
    }
    if (!bActive) {
        bHoldFired = false;
        lastBScrollMs = 0;
    }

    if (M5.BtnA.wasClicked() && !aHoldFired) {
        execute(uiModel.tapA());
    }
    if (M5.BtnB.wasClicked() && !bHoldWasFired && !bHoldFired) {
        execute(uiModel.tapB());
    }
}

void updateDisplaySleep()
{
    const DisplaySleepAction action = displaySleep.update(millis());
    if (action == DisplaySleepAction::Dim || action == DisplaySleepAction::Off) {
        applyDeviceSettings();
    }
}

void printDebugStatus();

void reportDebugStatus(uint32_t now)
{
    if (mode != Mode::Ui || static_cast<uint32_t>(now - lastDebugReportMs) < 5000) {
        return;
    }
    lastDebugReportMs = now;
    printDebugStatus();
}

void printDebugStatus()
{
    const auto &lora = u184.lora();
    Serial.printf("[HOST] page=%u level=%u unread=%u battery=%d link=%s\n", static_cast<unsigned>(uiModel.page()),
                  static_cast<unsigned>(uiModel.level()), static_cast<unsigned>(unreadMessages),
                  static_cast<int>(M5.Power.getBatteryLevel()), linkState());
    Serial.printf("[U184] status=%s ready=%u nodes=%u config=%u channel=%u lora=%u/%u preset=%u freq=%.3f tx=%d rxboost=%u hops=%u\n",
                  u184.lastStatus(), static_cast<unsigned>(u184.ready()), static_cast<unsigned>(u184.nodeCount()),
                  static_cast<unsigned>(u184.configKnown()), static_cast<unsigned>(u184.channelKnown()),
                  static_cast<unsigned>(lora.region),
                  static_cast<unsigned>(lora.channel_num), static_cast<unsigned>(lora.modem_preset),
                  static_cast<double>(lora.override_frequency), static_cast<int>(lora.tx_power),
                  static_cast<unsigned>(lora.sx126x_rx_boosted_gain), static_cast<unsigned>(lora.hop_limit));
    Serial.printf("[U184] channel primary name=%s psk-fnv=%s len=%u\n", u184.primaryChannelName(),
                  u184.primaryPskFingerprint(), static_cast<unsigned>(u184.primaryPskLength()));
    Serial.printf("[U184] firmware=%s hardware=%u metadata=%u\n", u184.firmwareVersion(),
                  static_cast<unsigned>(u184.hardwareModel()), static_cast<unsigned>(u184.metadataKnown()));
    if (u184.queueKnown()) {
        Serial.printf("[U184] queue result=%d free=%u max=%u\n", static_cast<int>(u184.lastQueueResult()),
                      static_cast<unsigned>(u184.queueFree()), static_cast<unsigned>(u184.queueMax()));
    }
    for (uint8_t i = 0; i < u184.nodeCount(); ++i) {
        const U184Node *node = u184.node(i);
        if (node != nullptr) {
            Serial.printf("[U184] node %c !%08lx %s %s heard=%lu snr=%.1f hops=%u via=%s\n", node->isMine ? '*' : '-',
                          static_cast<unsigned long>(node->nodeNum), node->shortName, node->longName,
                          static_cast<unsigned long>(node->lastHeard), static_cast<double>(node->snr),
                          static_cast<unsigned>(node->hasHopsAway ? node->hopsAway : 0), node->viaMqtt ? "MQTT" : "LoRa");
        }
    }
}

void pollDebugCommand()
{
    if (mode != Mode::Ui) {
        return;
    }
    while (Serial.available()) {
        const char character = static_cast<char>(Serial.read());
        if (character == '\r' || character == '\n') {
            if (debugCommandLength == 0) {
                continue;
            }
            debugCommand[debugCommandLength] = '\0';
            switch (parseDebugCommand(debugCommand)) {
            case DebugCommand::Status:
                printDebugStatus();
                break;
            case DebugCommand::Nodes:
                u184.requestNodes();
                break;
            case DebugCommand::Send:
                u184.sendText("U184 link check");
                break;
            case DebugCommand::RestoreCn470Defaults:
                u184.restoreCn470Defaults();
                break;
            case DebugCommand::EnterBridge:
                enterRawBridgeFromDebug(Mode::Bridge);
                return;
            case DebugCommand::EnterFlashBridge:
                enterRawBridgeFromDebug(Mode::FlashBridge);
                return;
            case DebugCommand::EnterWifiBridge:
                enterWifiBridge();
                return;
            case DebugCommand::CycleU184:
                powerCycleU184();
                Serial.println("[HOST] U184_POWER_CYCLED");
                break;
            case DebugCommand::Unknown:
                Serial.println("[U184] commands: status nodes send restore-cn470-defaults bridge flash-bridge wifi-bridge cycle-u184");
                break;
            }
            debugCommandLength = 0;
            displayDirty = true;
        } else if (character >= 32 && character <= 126 && debugCommandLength < sizeof(debugCommand) - 1) {
            debugCommand[debugCommandLength++] = character;
        } else {
            debugCommandLength = 0;
        }
    }
}

} // namespace

void setup()
{
    auto config = M5.config();
    config.clear_display = true;
    config.internal_spk = true;
    M5.begin(config);
    M5.Display.setRotation(0);
    loadDeviceSettings();
    uiCanvas.setColorDepth(16);
    uiCanvas.createSprite(M5.Display.width(), M5.Display.height());
    uiCanvas.setTextWrap(false, false);
    Serial.begin(115200);
    Serial1.setRxBufferSize(kU184UartBufferSize);
    Serial1.setTxBufferSize(kU184UartBufferSize);

    // Port C is U184's only accessible reset path in this installation.
    powerCycleU184();
    drawUi();
}

void loop()
{
    M5.update();
    handleButtons();
    if (mode == Mode::Ui) {
        const uint32_t now = millis();
        u184.loop(now);
        bool incomingMessage = false;
        const MessageRecord *latest = u184.newestMessage();
        if (latest != nullptr && !latest->outgoing && latest->receivedAtMs != 0 && latest->receivedAtMs != lastIncomingAlertMs) {
            lastIncomingAlertMs = latest->receivedAtMs;
            uint32_t activeTarget = MessageStore::kPrimaryTarget;
            char name[37] = {};
            bool active = false;
            const bool activeConversationUpdated = selectedTarget(activeTarget, name, sizeof(name), active) &&
                                                   uiModel.revealLatestIncoming(activeTarget, latest->target);
            if (!activeConversationUpdated && unreadMessages < 99) {
                ++unreadMessages;
            }
            incomingMessage = true;
            displayDirty = true;
        }
        const uint32_t queuedMessageId = u184.lastQueuedMessageId();
        const bool messageQueued = queuedMessageId != 0 && queuedMessageId != lastQueuedAlertId;
        if (messageQueued) {
            lastQueuedAlertId = queuedMessageId;
        }
        const uint32_t deliveredMessageId = u184.lastDeliveredMessageId();
        const bool directMessageDelivered = deliveredMessageId != 0 && deliveredMessageId != lastDeliveredAlertId;
        if (directMessageDelivered) {
            lastDeliveredAlertId = deliveredMessageId;
        }
        if (incomingMessage) {
            playNotificationTone(NotificationTone::IncomingMessage);
        } else if (directMessageDelivered) {
            playNotificationTone(NotificationTone::DirectMessageDelivered);
            displayDirty = true;
        } else if (messageQueued) {
            playNotificationTone(NotificationTone::MessageQueued);
        }
        syncUiModel(now);
        if (u184.ready() != lastReadyState) {
            lastReadyState = u184.ready();
            displayDirty = true;
        }
        if (u184.nodeRevision() != lastNodeRevision) {
            lastNodeRevision = u184.nodeRevision();
            displayDirty = true;
        }
        if (u184.refreshingNodes()) {
            // Start next periodic refresh 30 seconds after this snapshot has
            // finished, not from its initial request time.
            lastNodeRefreshMs = now;
        } else if (u184.ready() && static_cast<uint32_t>(now - lastNodeRefreshMs) >= kNodeRefreshIntervalMs) {
            u184.requestNodes();
        }
        pollDebugCommand();
        reportDebugStatus(now);
        if (static_cast<uint32_t>(now - lastStatusBarRefreshMs) >= kNodeRefreshIntervalMs) {
            lastStatusBarRefreshMs = now;
            displayDirty = true;
        }
    } else if (mode == Mode::WifiBridge) {
        pumpWifiBridge();
    } else {
        pumpBridge();
    }

    updateDisplaySleep();
    if (displayDirty && displaySleep.state() != DisplaySleepState::Off) {
        drawUi();
    }
}
