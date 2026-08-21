// SPDX-License-Identifier: GPL-3.0-or-later

#include <M5Unified.h>

#include "debug_command.h"
#include "radio_profile.h"
#include "u184_client.h"
#include "u184_power_cycle.h"
#include "ui_model.h"

namespace {

constexpr int8_t kU184RxPin = 10;
constexpr int8_t kU184TxPin = 9;
constexpr uint32_t kU184Baud = 115200;
constexpr uint32_t kHoldMs = 1000;
constexpr uint32_t kFastScrollRepeatMs = 120;
constexpr uint32_t kNodeRefreshIntervalMs = 30000;
constexpr uint32_t kRecoveryModeHoldMs = 3000;
constexpr uint32_t kRecoveryBootHoldMs = 4000;
constexpr size_t kBridgeBurst = 192;
constexpr uint8_t kChatRows = 4;
constexpr uint8_t kTranscriptRows = 3;
constexpr uint8_t kTemplateRows = 6;
constexpr uint16_t kFocusedRowColor = 0x0018;

constexpr const char *kTemplates[] = {
    "OK",          "Received",    "On my way", "Need help",   "Please reply", "Range test",
    "Copy that",   "Stand by",    "ETA 5 min", "All clear",   "Call me",
};

enum class Mode : uint8_t { Ui, Bridge, Recovery };

Mode mode = Mode::Ui;
UiModel uiModel;
U184Client u184;
bool displayDirty = true;
bool aHoldFired = false;
bool bHoldFired = false;
bool recoveryModeHoldFired = false;
bool recoveryBootHoldFired = false;
char previousStatus[34] = "";
uint32_t lastDebugReportMs = 0;
uint32_t lastStatusBarRefreshMs = 0;
uint32_t lastNodeRefreshMs = 0;
uint32_t lastBScrollMs = 0;
uint32_t lastIncomingAlertMs = 0;
uint8_t unreadMessages = 0;
char debugCommand[20] = {};
uint8_t debugCommandLength = 0;

void copyText(char *destination, size_t size, const char *source)
{
    snprintf(destination, size, "%s", source == nullptr ? "" : source);
}

void text(int16_t x, int16_t y, const char *value, uint16_t color = TFT_WHITE, uint8_t size = 1)
{
    M5.Display.setTextSize(size);
    M5.Display.setTextColor(color, TFT_BLACK);
    M5.Display.setCursor(x, y);
    M5.Display.print(value);
}

void line(int16_t y, uint16_t color = TFT_DARKGREY)
{
    M5.Display.drawFastHLine(0, y, M5.Display.width(), color);
}

void clippedText(int16_t x, int16_t y, const char *value, uint16_t color, uint8_t size, uint8_t characters)
{
    char clipped[32] = {};
    const char *source = value == nullptr ? "" : value;
    const size_t sourceLength = strlen(source);
    const size_t length = sourceLength > characters ? characters : sourceLength;
    memcpy(clipped, source, length);
    if (sourceLength > characters && characters > 1) {
        clipped[characters - 1] = '.';
    }
    text(x, y, clipped, color, size);
}

void wrappedText(int16_t x, int16_t y, const char *value, uint16_t color, uint8_t size, uint8_t lines)
{
    const uint8_t charsPerLine = size == 1 ? 20 : 10;
    const uint8_t lineHeight = size == 1 ? 10 : 17;
    const char *cursor = value == nullptr ? "" : value;
    for (uint8_t row = 0; row < lines && *cursor; ++row) {
        char chunk[22] = {};
        const size_t remaining = strlen(cursor);
        const size_t count = remaining > charsPerLine ? charsPerLine : remaining;
        memcpy(chunk, cursor, count);
        chunk[count] = '\0';
        text(x, y + row * lineHeight, chunk, color, size);
        cursor += count;
    }
}

bool expectedRadioProfile()
{
    const CardputerRadioProfile profile = cardputerRadioProfile();
    const auto &lora = u184.lora();
    return u184.configKnown() && lora.region == meshtastic_Config_LoRaConfig_RegionCode_CN &&
           lora.channel_num == profile.channelNum &&
           lora.override_frequency > profile.frequencyOverrideMHz - 0.001f &&
           lora.override_frequency < profile.frequencyOverrideMHz + 0.001f && lora.tx_power == profile.transmitPowerDbm &&
           lora.sx126x_rx_boosted_gain == profile.rxBoostedGain && lora.hop_limit == profile.hopLimit &&
           lora.modem_preset == meshtastic_Config_LoRaConfig_ModemPreset_LONG_FAST &&
           u184.primaryChannelMatchesLockedProfile();
}

bool targetAt(uint8_t index, uint32_t &target, char *name, size_t nameSize, bool &active)
{
    return u184.targetAt(index, target, name, nameSize, active);
}

bool selectedTarget(uint32_t &target, char *name, size_t nameSize, bool &active)
{
    return targetAt(uiModel.targetIndex(), target, name, nameSize, active);
}

void syncUiModel()
{
    uiModel.setTargetCount(u184.targetCount());
    uiModel.setNodeCount(u184.nodeCount());
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    if (selectedTarget(target, name, sizeof(name), active)) {
        uiModel.setSelectedMessageCount(u184.messageCountForTarget(target));
    }
}

const char *linkState()
{
    if (mode == Mode::Bridge) {
        return "RAW";
    }
    if (mode == Mode::Recovery) {
        return "REC";
    }
    return u184.ready() ? "OK" : "..";
}

void drawBell(int16_t x, int16_t y, bool hasUnread)
{
    const uint16_t color = hasUnread ? TFT_YELLOW : TFT_DARKGREY;
    M5.Display.fillRoundRect(x + 2, y + 3, 8, 8, 3, color);
    M5.Display.drawFastHLine(x + 1, y + 11, 10, color);
    M5.Display.fillCircle(x + 6, y + 14, 1, color);
}

void drawBattery(int16_t x, int16_t y, int32_t percentage)
{
    const int32_t clamped = percentage < 0 ? 0 : (percentage > 100 ? 100 : percentage);
    const uint16_t color = clamped <= 15 ? TFT_RED : (clamped <= 35 ? TFT_YELLOW : TFT_GREEN);
    M5.Display.drawRoundRect(x, y, 18, 10, 2, TFT_WHITE);
    M5.Display.fillRect(x + 18, y + 3, 2, 4, TFT_WHITE);
    const int16_t fillWidth = static_cast<int16_t>((14 * clamped + 99) / 100);
    if (fillWidth > 0) {
        M5.Display.fillRoundRect(x + 2, y + 2, fillWidth, 6, 1, color);
    }
}

void drawNodeIcon(int16_t x, int16_t y)
{
    M5.Display.fillCircle(x + 4, y + 4, 3, TFT_WHITE);
    M5.Display.fillCircle(x + 11, y + 4, 3, TFT_WHITE);
    M5.Display.fillRoundRect(x + 1, y + 8, 13, 5, 2, TFT_WHITE);
}

void drawStatusBar()
{
    M5.Display.fillRect(0, 0, M5.Display.width(), 20, TFT_DARKCYAN);
    drawBell(2, 1, unreadMessages != 0);
    drawNodeIcon(17, 2);
    const int32_t battery = M5.Power.getBatteryLevel();
    char value[16] = {};
    snprintf(value, sizeof(value), "%u/%u %s", static_cast<unsigned>(u184.activeNodeCount(millis())),
             static_cast<unsigned>(u184.targetCount() - 1), linkState());
    text(33, 5, value, TFT_WHITE, 1);
    drawBattery(M5.Display.width() - 22, 5, battery);
    line(20, TFT_CYAN);
}

void drawFooter(const char *left, const char *right)
{
    const int16_t bottom = M5.Display.height() - 25;
    M5.Display.fillRect(0, bottom, M5.Display.width(), 25, TFT_DARKGREY);
    text(3, bottom + 3, left, TFT_WHITE, 1);
    text(3, bottom + 13, right, TFT_CYAN, 1);
}

void drawChatList()
{
    const uint8_t count = u184.targetCount();
    const uint8_t selected = uiModel.targetIndex();
    uint8_t first = 0;
    if (selected >= kChatRows) {
        first = selected - kChatRows + 1;
    }
    const uint8_t maxFirst = count > kChatRows ? count - kChatRows : 0;
    if (first > maxFirst) {
        first = maxFirst;
    }

    char title[32] = {};
    snprintf(title, sizeof(title), "CHATS  %u/%u", static_cast<unsigned>(selected + 1), static_cast<unsigned>(count));
    text(4, 28, title, TFT_CYAN, 1);
    text(74, 28, "PRIMARY + NODES", TFT_DARKGREY, 1);
    line(42);

    for (uint8_t row = 0; row < kChatRows && first + row < count; ++row) {
        const uint8_t index = first + row;
        const int16_t y = 49 + row * 40;
        uint32_t target = MessageStore::kPrimaryTarget;
        char name[37] = {};
        bool active = false;
        if (!targetAt(index, target, name, sizeof(name), active)) {
            continue;
        }
        const bool focused = index == selected;
        if (focused) {
            M5.Display.fillRoundRect(2, y - 3, M5.Display.width() - 4, 36, 3, kFocusedRowColor);
        }
        char rowTitle[30] = {};
        snprintf(rowTitle, sizeof(rowTitle), "%c %s%s", index == 0 ? '#' : '*', name, active ? "" : " (old)");
        clippedText(6, y, rowTitle, focused ? TFT_WHITE : TFT_LIGHTGREY, 1, 20);
        const MessageRecord *latest = u184.messageForTarget(target, 0);
        if (latest == nullptr) {
            text(6, y + 12, "No messages", TFT_DARKGREY, 1);
        } else {
            char preview[31] = {};
            snprintf(preview, sizeof(preview), "%s %s", latest->outgoing ? "ME:" : "IN:", latest->text);
            clippedText(6, y + 12, preview, latest->outgoing ? TFT_CYAN : TFT_GREEN, 1, 20);
        }
        char state[24] = {};
        snprintf(state, sizeof(state), "%s  %u text%s", index == 0 ? "PRIMARY" : (active ? "ACTIVE" : "CACHED"),
                 static_cast<unsigned>(u184.messageCountForTarget(target)),
                 u184.messageCountForTarget(target) == 1 ? "" : "s");
        text(6, y + 24, state, focused ? TFT_YELLOW : TFT_DARKGREY, 1);
    }
    drawFooter("A OPEN  B SCROLL", "A hold BACK / B hold FAST");
}

void drawRootChats()
{
    const MessageRecord *latest = u184.newestMessage();
    text(4, 29, "CHATS", TFT_CYAN, 2);
    text(4, 52, "Primary + all nodes", TFT_LIGHTGREY, 1);
    line(66);
    if (latest == nullptr) {
        text(6, 84, "No messages yet", TFT_YELLOW, 1);
    } else {
        char sender[22] = {};
        snprintf(sender, sizeof(sender), "%s !%08lx", latest->outgoing ? "ME" : "LATEST", static_cast<unsigned long>(latest->peer));
        text(6, 80, sender, latest->outgoing ? TFT_CYAN : TFT_GREEN, 1);
        wrappedText(6, 94, latest->text, TFT_WHITE, 1, 3);
    }
    char summary[29] = {};
    snprintf(summary, sizeof(summary), "%u chats  %u active <1h", static_cast<unsigned>(u184.targetCount()),
             static_cast<unsigned>(u184.activeNodeCount(millis())));
    text(6, 157, summary, TFT_LIGHTGREY, 1);
    text(6, 176, "B opens scrollable chat list", TFT_DARKGREY, 1);
    drawFooter("A TAB", "B OPEN CHATS / A hold USB");
}

void drawRootMesh()
{
    text(4, 29, "MESH", TFT_CYAN, 2);
    line(52);
    text(6, 57, u184.ready() ? "NODES  B opens full list" : "U184 CONNECTING", u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    const uint8_t previewCount = u184.nodeCount() > 4 ? 4 : u184.nodeCount();
    for (uint8_t i = 0; i < previewCount; ++i) {
        const U184Node *node = u184.node(i);
        if (node == nullptr) {
            continue;
        }
        const bool active = u184.nodeActive(i, millis());
        char row[31] = {};
        snprintf(row, sizeof(row), "%c %s%s", node->isMine ? '@' : '*', node->longName,
                 active ? "" : " (old)");
        clippedText(7, 73 + i * 26, row, active || node->isMine ? TFT_WHITE : TFT_DARKGREY, 1, 20);
        if (i + 1 < previewCount) {
            line(88 + i * 26, TFT_DARKGREY);
        }
    }
    if (previewCount == 0) {
        text(7, 84, "Waiting for NodeDB", TFT_DARKGREY, 1);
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
    const uint8_t count = u184.nodeCount();
    const uint8_t selected = uiModel.nodeIndex();
    uint8_t first = selected >= kChatRows ? selected - kChatRows + 1 : 0;
    const uint8_t maxFirst = count > kChatRows ? count - kChatRows : 0;
    if (first > maxFirst) {
        first = maxFirst;
    }

    char title[22] = {};
    snprintf(title, sizeof(title), "N:%u  A:%u (<1h)", static_cast<unsigned>(count),
             static_cast<unsigned>(u184.activeNodeCount(millis())));
    text(4, 28, title, TFT_CYAN, 1);
    text(4, 40, "ACTIVE = heard within 1h", TFT_DARKGREY, 1);
    line(51);

    if (count == 0) {
        text(7, 72, "No nodes received yet", TFT_YELLOW, 1);
    }
    for (uint8_t row = 0; row < kChatRows && first + row < count; ++row) {
        const uint8_t index = first + row;
        const U184Node *node = u184.node(index);
        if (node == nullptr) {
            continue;
        }
        const int16_t y = 57 + row * 39;
        const bool focused = index == selected;
        const bool active = u184.nodeActive(index, millis());
        if (focused) {
            M5.Display.fillRoundRect(2, y - 3, M5.Display.width() - 4, 36, 3, kFocusedRowColor);
        }
        char titleLine[30] = {};
        snprintf(titleLine, sizeof(titleLine), "%c %s", node->isMine ? '@' : '*', node->longName);
        clippedText(6, y, titleLine, focused ? TFT_WHITE : (active || node->isMine ? TFT_LIGHTGREY : TFT_DARKGREY), 1, 20);
        char hardware[18] = {};
        hardwareName(node->hardwareModel, hardware, sizeof(hardware));
        char detail[31] = {};
        snprintf(detail, sizeof(detail), "%s  %s", hardware, roleName(node->role));
        clippedText(6, y + 12, detail, focused ? TFT_CYAN : TFT_DARKGREY, 1, 20);
        char state[28] = {};
        if (node->isMine) {
            snprintf(state, sizeof(state), "THIS U184");
        } else if (active) {
            snprintf(state, sizeof(state), "ACTIVE  SNR %.1f", static_cast<double>(node->snr));
        } else {
            snprintf(state, sizeof(state), "CACHED / >1h");
        }
        text(6, y + 24, state, focused ? TFT_YELLOW : TFT_DARKGREY, 1);
    }
    drawFooter("A INFO  B SCROLL", "A hold BACK / B hold FAST");
}

void drawNodeDetails()
{
    const U184Node *node = u184.node(uiModel.nodeIndex());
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
    char identity[28] = {};
    snprintf(identity, sizeof(identity), "!%08lx  %s", static_cast<unsigned long>(node->nodeNum), node->isMine ? "THIS U184" : "REMOTE");
    text(5, 58, identity, TFT_LIGHTGREY, 1);
    char type[31] = {};
    snprintf(type, sizeof(type), "%s / %s", hardware, roleName(node->role));
    clippedText(5, 72, type, TFT_WHITE, 1, 20);
    char link[31] = {};
    snprintf(link, sizeof(link), "%s  SNR %.1f  %s", node->viaMqtt ? "MQTT" : "LoRa", static_cast<double>(node->snr),
             node->hasHopsAway ? "hops known" : "hops unknown");
    clippedText(5, 86, link, TFT_LIGHTGREY, 1, 20);
    if (node->hasHopsAway) {
        char hops[22] = {};
        snprintf(hops, sizeof(hops), "Hops: %u", static_cast<unsigned>(node->hopsAway));
        text(5, 100, hops, TFT_LIGHTGREY, 1);
    }
    text(5, 114, u184.nodeActive(uiModel.nodeIndex(), millis()) ? "Active: heard within 1 hour" : "Active: not heard in 1 hour",
         u184.nodeActive(uiModel.nodeIndex(), millis()) ? TFT_GREEN : TFT_DARKGREY, 1);
    if (node->hasPosition) {
        char position[31] = {};
        snprintf(position, sizeof(position), "Pos %.4f, %.4f", static_cast<double>(node->latitudeI) / 10000000.0,
                 static_cast<double>(node->longitudeI) / 10000000.0);
        clippedText(5, 128, position, TFT_WHITE, 1, 21);
    } else {
        text(5, 128, "Position: unavailable", TFT_DARKGREY, 1);
    }
    const float distanceKm = u184.distanceToMineKm(node->nodeNum);
    if (distanceKm >= 0.0f) {
        char distance[26] = {};
        snprintf(distance, sizeof(distance), "Distance: %.1f km", static_cast<double>(distanceKm));
        text(5, 142, distance, TFT_WHITE, 1);
    } else {
        text(5, 142, "Distance: no local fix", TFT_DARKGREY, 1);
    }
    if (node->hasDeviceMetrics) {
        char power[25] = {};
        snprintf(power, sizeof(power), "Node power: %u%% %.2fV", static_cast<unsigned>(node->batteryLevel),
                 static_cast<double>(node->voltage));
        text(5, 156, power, TFT_LIGHTGREY, 1);
    }
    drawFooter(node->isMine ? "A PRIMARY CHAT" : "A OPEN CHAT", "A hold BACK");
}

void drawMessageBubble(int16_t y, const MessageRecord &message)
{
    const uint16_t fill = message.outgoing ? TFT_DARKCYAN : TFT_DARKGREY;
    const uint16_t sender = message.outgoing ? TFT_CYAN : TFT_GREEN;
    M5.Display.fillRoundRect(3, y, M5.Display.width() - 6, 43, 3, fill);
    char title[20] = {};
    snprintf(title, sizeof(title), "%s !%08lx", message.outgoing ? "ME" : "FROM", static_cast<unsigned long>(message.peer));
    text(7, y + 4, title, sender, 1);
    wrappedText(7, y + 16, message.text, TFT_WHITE, 1, 2);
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
            const uint8_t index = static_cast<uint8_t>((uiModel.messageIndex() + row) % count);
            const MessageRecord *message = u184.messageForTarget(target, index);
            if (message != nullptr) {
                drawMessageBubble(58 + row * 49, *message);
            }
        }
    }
    drawFooter("A REPLY  B SCROLL", "A hold BACK / B hold FAST");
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
    const uint8_t templateCount = sizeof(kTemplates) / sizeof(kTemplates[0]);
    uint8_t first = uiModel.templateIndex() >= kTemplateRows ? uiModel.templateIndex() - kTemplateRows + 1 : 0;
    const uint8_t maxFirst = templateCount > kTemplateRows ? templateCount - kTemplateRows : 0;
    if (first > maxFirst) {
        first = maxFirst;
    }
    for (uint8_t rowIndex = 0; rowIndex < kTemplateRows && first + rowIndex < templateCount; ++rowIndex) {
        const uint8_t i = first + rowIndex;
        const int16_t y = 57 + rowIndex * 23;
        const bool selected = i == uiModel.templateIndex();
        if (selected) {
            M5.Display.fillRoundRect(3, y - 2, M5.Display.width() - 6, 18, 3, kFocusedRowColor);
        }
        char row[26] = {};
        snprintf(row, sizeof(row), "%c %s", selected ? '>' : ' ', kTemplates[i]);
        text(7, y, row, selected ? TFT_GREEN : TFT_WHITE, 1);
    }
    drawFooter("A SEND  B NEXT", "A hold BACK / B hold FAST");
}

void drawRadio()
{
    const CardputerRadioProfile profile = cardputerRadioProfile();
    text(4, 29, "LOCKED RADIO", TFT_CYAN, 1);
    line(43);
    text(4, 59, "CN470  478.875 MHz", TFT_WHITE, 1);
    char value[28] = {};
    snprintf(value, sizeof(value), "%d dBm  LongFast", static_cast<int>(profile.transmitPowerDbm));
    text(4, 74, value, TFT_WHITE, 1);
    text(4, 89, "mesh-HZW primary", TFT_WHITE, 1);
    text(4, 113, expectedRadioProfile() ? "Profile active" : "Change only by USB",
         expectedRadioProfile() ? TFT_GREEN : TFT_YELLOW, 1);
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A TAB", "Profile USB-only / A+B REC");
}

void drawBridge()
{
    text(4, 30, "USB BRIDGE", TFT_GREEN, 2);
    line(52);
    text(4, 67, "Mac USB <-> U184 UART", TFT_WHITE, 1);
    text(4, 84, "Web / CLI config", TFT_WHITE, 1);
    text(4, 116, "Close client first.", TFT_ORANGE, 1);
    text(4, 132, "Hold A: chat UI", TFT_YELLOW, 1);
    drawFooter("RAW UART ACTIVE", "A hold UI / A+B REC");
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
    M5.Display.fillScreen(TFT_BLACK);
    drawStatusBar();
    if (mode == Mode::Bridge) {
        drawBridge();
    } else if (mode == Mode::Recovery) {
        drawRecovery();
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
        }
    }
    copyText(previousStatus, sizeof(previousStatus), u184.lastStatus());
    displayDirty = false;
}

void enterUiMode()
{
    mode = Mode::Ui;
    u184.begin(kU184RxPin, kU184TxPin, kU184Baud);
    displayDirty = true;
}

void enterRawBridge(Mode nextMode)
{
    mode = nextMode;
    Serial1.begin(kU184Baud, SERIAL_8N1, kU184RxPin, kU184TxPin);
    displayDirty = true;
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
    for (size_t sent = 0; Serial.available() && sent < kBridgeBurst; ++sent) {
        Serial1.write(static_cast<uint8_t>(Serial.read()));
    }
    for (size_t sent = 0; Serial1.available() && sent < kBridgeBurst; ++sent) {
        Serial.write(static_cast<uint8_t>(Serial1.read()));
    }
}

void execute(UiAction action)
{
    switch (action) {
    case UiAction::OpenChatList:
    case UiAction::OpenNodeList:
    case UiAction::OpenNodeDetails:
        break;
    case UiAction::OpenConversation: {
        // Mesh node detail opens a direct conversation for selected remote;
        // own-node detail intentionally maps to primary channel instead.
        if (uiModel.page() == UiPage::Mesh) {
            const U184Node *node = u184.node(uiModel.nodeIndex());
            uiModel.setTargetIndex(node != nullptr && !node->isMine ? u184.targetIndexForNode(node->nodeNum) : 0);
            syncUiModel();
        }
        unreadMessages = 0;
        break;
    }
    case UiAction::SendSelectedTemplate: {
        uint32_t target = MessageStore::kPrimaryTarget;
        char name[37] = {};
        bool active = false;
        if (selectedTarget(target, name, sizeof(name), active) &&
            u184.sendTextToTarget(kTemplates[uiModel.templateIndex()], target)) {
            uiModel.finishReply();
        }
        break;
    }
    case UiAction::RefreshNodes:
        u184.requestNodes();
        break;
    case UiAction::OpenUsbBridge:
        enterRawBridge(Mode::Bridge);
        return;
    case UiAction::OpenReplyComposer:
    case UiAction::None:
        break;
    }
    displayDirty = true;
}

void handleButtons()
{
    const bool aActive = M5.BtnA.isPressed() || M5.BtnA.isHolding();
    const bool bActive = M5.BtnB.isPressed() || M5.BtnB.isHolding();

    if (aActive && bActive && !recoveryModeHoldFired && M5.BtnA.pressedFor(kRecoveryModeHoldMs) &&
        M5.BtnB.pressedFor(kRecoveryModeHoldMs)) {
        recoveryModeHoldFired = true;
        enterRawBridge(Mode::Recovery);
        return;
    }
    if (!aActive || !bActive) {
        recoveryModeHoldFired = false;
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
    const uint32_t now = millis();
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
    Serial.printf("[U184] status=%s ready=%u nodes=%u locked=%u lora=%u/%u preset=%u freq=%.3f tx=%d rxboost=%u hops=%u\n",
                  u184.lastStatus(), static_cast<unsigned>(u184.ready()), static_cast<unsigned>(u184.nodeCount()),
                  static_cast<unsigned>(expectedRadioProfile()), static_cast<unsigned>(lora.region),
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
            case DebugCommand::ApplyLockedProfile:
                u184.applyLockedProfile();
                break;
            case DebugCommand::CycleU184:
                powerCycleU184();
                break;
            case DebugCommand::Unknown:
                Serial.println("[U184] commands: status nodes send apply-profile cycle-u184");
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
    M5.Speaker.setVolume(64);
    M5.Display.setRotation(0);
    M5.Display.setTextWrap(false, false);
    Serial.begin(115200);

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
        const MessageRecord *latest = u184.newestMessage();
        if (latest != nullptr && !latest->outgoing && latest->receivedAtMs != 0 && latest->receivedAtMs != lastIncomingAlertMs) {
            lastIncomingAlertMs = latest->receivedAtMs;
            if (unreadMessages < 99) {
                ++unreadMessages;
            }
            M5.Speaker.tone(1760, 90);
            displayDirty = true;
        }
        syncUiModel();
        if (u184.refreshingNodes()) {
            // Start next periodic refresh 30 seconds after this snapshot has
            // finished, not from its initial request time.
            lastNodeRefreshMs = now;
        } else if (u184.ready() && static_cast<uint32_t>(now - lastNodeRefreshMs) >= kNodeRefreshIntervalMs) {
            if (u184.requestNodes()) {
                displayDirty = true;
            }
        }
        pollDebugCommand();
        reportDebugStatus(now);
        if (static_cast<uint32_t>(now - lastStatusBarRefreshMs) >= 15000) {
            lastStatusBarRefreshMs = now;
            displayDirty = true;
        }
    } else {
        pumpBridge();
    }

    if (strcmp(previousStatus, u184.lastStatus()) != 0) {
        displayDirty = true;
    }
    if (displayDirty) {
        drawUi();
    }
}
