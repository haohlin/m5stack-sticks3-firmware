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
constexpr uint32_t kHoldMs = 2000;
constexpr uint32_t kRecoveryModeHoldMs = 3000;
constexpr uint32_t kRecoveryBootHoldMs = 4000;
constexpr size_t kBridgeBurst = 192;

constexpr const char *kTemplates[] = {
    "OK", "Received", "On my way", "Need help", "Please reply", "Range test",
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

const char *pageName(UiPage page)
{
    switch (page) {
    case UiPage::Inbox:
        return "INBOX";
    case UiPage::Targets:
        return "NODES";
    case UiPage::Radio:
        return "RADIO";
    }
    return "U184";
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

bool selectedTarget(uint32_t &target, char *name, size_t nameSize, bool &active)
{
    return u184.targetAt(uiModel.targetIndex(), target, name, nameSize, active);
}

void syncUiModel()
{
    uiModel.setTargetCount(u184.targetCount());
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    if (uiModel.page() == UiPage::Targets) {
        selectedTarget(target, name, sizeof(name), active);
    }
    uiModel.setMessageCount(u184.messageCountForTarget(target));
}

void drawStatusBar()
{
    M5.Display.fillRect(0, 0, M5.Display.width(), 20, TFT_DARKCYAN);
    const int32_t battery = M5.Power.getBatteryLevel();
    char value[24] = {};
    snprintf(value, sizeof(value), "U%u N%u/%u B%d", static_cast<unsigned>(unreadMessages),
             static_cast<unsigned>(u184.targetCount() - 1), static_cast<unsigned>(u184.activeNodeCount()),
             static_cast<int>(battery < 0 ? 0 : battery));
    text(3, 5, value, TFT_WHITE, 1);
    text(107, 5, u184.ready() ? "OK" : "..", u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    line(20, TFT_CYAN);
}

void drawFooter(const char *left, const char *right)
{
    const int16_t bottom = M5.Display.height() - 25;
    M5.Display.fillRect(0, bottom, M5.Display.width(), 25, TFT_DARKGREY);
    text(3, bottom + 3, left, TFT_WHITE, 1);
    text(3, bottom + 13, right, TFT_CYAN, 1);
}

void drawRootInbox()
{
    const uint8_t count = u184.messageCountForTarget(MessageStore::kPrimaryTarget);
    const MessageRecord *message = u184.messageForTarget(MessageStore::kPrimaryTarget, uiModel.messageIndex());
    text(4, 29, "INBOX / PRIMARY", TFT_CYAN, 1);
    char value[32] = {};
    snprintf(value, sizeof(value), "%u message%s", static_cast<unsigned>(count), count == 1 ? "" : "s");
    text(4, 44, value, count ? TFT_GREEN : TFT_YELLOW, 1);
    line(60);
    if (message == nullptr) {
        text(4, 76, "No primary messages", TFT_YELLOW, 1);
        text(4, 91, "Select NODES to chat", TFT_DARKGREY, 1);
    } else {
        snprintf(value, sizeof(value), "%s !%08lx", message->outgoing ? "ME>" : "FROM", static_cast<unsigned long>(message->peer));
        text(4, 70, value, message->outgoing ? TFT_CYAN : TFT_GREEN, 1);
        wrappedText(4, 85, message->text, TFT_WHITE, 1, 8);
    }
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A NEXT  B NEXT", "B hold READ / A USB");
}

void drawTargets()
{
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    selectedTarget(target, name, sizeof(name), active);
    char value[36] = {};
    snprintf(value, sizeof(value), "NODES  %u/%u", static_cast<unsigned>(uiModel.targetIndex() + 1),
             static_cast<unsigned>(u184.targetCount()));
    text(4, 29, value, TFT_CYAN, 1);
    line(43);
    text(4, 57, target == MessageStore::kPrimaryTarget ? "PRIMARY CHANNEL" : "DIRECT NODE", TFT_DARKGREY, 1);
    wrappedText(4, 73, name, TFT_WHITE, 2, 2);
    snprintf(value, sizeof(value), "%s  %s", target == MessageStore::kPrimaryTarget ? "mesh-HZW" : "node", active ? "ACTIVE" : "CACHED");
    text(4, 112, value, active ? TFT_GREEN : TFT_YELLOW, 1);
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A NEXT  B NEXT", "B hold OPEN / A USB");
}

void drawTargetActions()
{
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    selectedTarget(target, name, sizeof(name), active);
    text(4, 29, "SELECT ACTION", TFT_CYAN, 1);
    wrappedText(4, 44, name, TFT_WHITE, 1, 2);
    line(68);
    const bool viewing = uiModel.targetAction() == TargetAction::ViewMessages;
    text(8, 86, viewing ? "> VIEW MESSAGES" : "  VIEW MESSAGES", viewing ? TFT_GREEN : TFT_WHITE, 1);
    text(8, 108, viewing ? "  SEND CANNED" : "> SEND CANNED", viewing ? TFT_WHITE : TFT_GREEN, 1);
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A BACK  B NEXT", "B hold SELECT");
}

void drawConversation(bool detail)
{
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    selectedTarget(target, name, sizeof(name), active);
    const MessageRecord *message = u184.messageForTarget(target, uiModel.messageIndex());
    text(4, 29, detail ? "MESSAGE" : "MESSAGES", TFT_CYAN, 1);
    wrappedText(4, 43, name, TFT_WHITE, 1, 2);
    line(66);
    if (message == nullptr) {
        text(4, 78, "No messages", TFT_YELLOW, 1);
    } else {
        char value[28] = {};
        snprintf(value, sizeof(value), "%s !%08lx", message->outgoing ? "ME>" : "FROM", static_cast<unsigned long>(message->peer));
        text(4, 76, value, message->outgoing ? TFT_CYAN : TFT_GREEN, 1);
        wrappedText(4, 92, message->text, TFT_WHITE, 1, detail ? 10 : 7);
    }
    drawFooter(detail ? "A BACK" : "A BACK  B NEXT", detail ? "" : "B hold READ");
}

void drawCannedMessages()
{
    uint32_t target = MessageStore::kPrimaryTarget;
    char name[37] = {};
    bool active = false;
    selectedTarget(target, name, sizeof(name), active);
    text(4, 29, "SEND CANNED", TFT_CYAN, 1);
    wrappedText(4, 43, name, TFT_WHITE, 1, 2);
    line(66);
    text(4, 82, kTemplates[uiModel.templateIndex()], TFT_GREEN, 2);
    text(4, 122, target == MessageStore::kPrimaryTarget ? "primary channel" : "direct node", TFT_DARKGREY, 1);
    text(4, 184, u184.ready() ? "Ready to queue" : "Waiting for U184", u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    drawFooter("A BACK  B NEXT", "B hold SEND");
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
    text(4, 113, expectedRadioProfile() ? "Profile active" : "Change only by USB", expectedRadioProfile() ? TFT_GREEN : TFT_YELLOW,
         1);
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A NEXT", "A hold USB / A+B REC");
}

void drawBridge()
{
    text(4, 30, "USB BRIDGE", TFT_GREEN, 2);
    line(52);
    text(4, 67, "Mac USB <-> U184 UART", TFT_WHITE, 1);
    text(4, 84, "Web / CLI config", TFT_WHITE, 1);
    text(4, 116, "Close client first.", TFT_ORANGE, 1);
    text(4, 132, "Hold A: standalone UI", TFT_YELLOW, 1);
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
    if (mode == Mode::Bridge) {
        drawBridge();
    } else if (mode == Mode::Recovery) {
        drawRecovery();
    } else {
        drawStatusBar();
        if (uiModel.level() == UiLevel::TargetActions) {
            drawTargetActions();
        } else if (uiModel.level() == UiLevel::Conversation) {
            drawConversation(false);
        } else if (uiModel.level() == UiLevel::MessageDetail) {
            drawConversation(true);
        } else if (uiModel.level() == UiLevel::CannedMessages) {
            drawCannedMessages();
        } else {
            switch (uiModel.page()) {
            case UiPage::Inbox:
                drawRootInbox();
                break;
            case UiPage::Targets:
                drawTargets();
                break;
            case UiPage::Radio:
                drawRadio();
                break;
            }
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
    case UiAction::SendSelectedTemplate: {
        uint32_t target = MessageStore::kPrimaryTarget;
        char name[37] = {};
        bool active = false;
        if (selectedTarget(target, name, sizeof(name), active)) {
            u184.sendTextToTarget(kTemplates[uiModel.templateIndex()], target);
        }
        break;
    }
    case UiAction::OpenUsbBridge:
        enterRawBridge(Mode::Bridge);
        return;
    case UiAction::OpenTarget:
    case UiAction::OpenConversation:
    case UiAction::OpenMessage:
    case UiAction::OpenCannedMessages:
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
    if (bActive && !bHoldFired && M5.BtnB.pressedFor(kHoldMs)) {
        bHoldFired = true;
        execute(uiModel.holdB());
    }
    if (!bActive) {
        bHoldFired = false;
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
    Serial.printf("[U184] status=%s ready=%u nodes=%u lora=%u/%u preset=%u freq=%.3f tx=%d rxboost=%u hops=%u\n", u184.lastStatus(),
                  static_cast<unsigned>(u184.ready()), static_cast<unsigned>(u184.nodeCount()),
                  static_cast<unsigned>(lora.region), static_cast<unsigned>(lora.channel_num),
                  static_cast<unsigned>(lora.modem_preset), static_cast<double>(lora.override_frequency),
                  static_cast<int>(lora.tx_power), static_cast<unsigned>(lora.sx126x_rx_boosted_gain),
                  static_cast<unsigned>(lora.hop_limit));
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
        if (uiModel.page() == UiPage::Inbox && uiModel.level() == UiLevel::Root) {
            unreadMessages = 0;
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
