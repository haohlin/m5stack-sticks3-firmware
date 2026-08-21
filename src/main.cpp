// SPDX-License-Identifier: GPL-3.0-or-later

#include <M5Unified.h>

#include "u184_client.h"
#include "ui_model.h"

namespace {

constexpr int8_t kU184RxPin = 10;
constexpr int8_t kU184TxPin = 9;
constexpr uint32_t kU184Baud = 115200;
constexpr uint32_t kHoldMs = 1800;
constexpr uint32_t kRecoveryModeHoldMs = 3000;
constexpr uint32_t kRecoveryBootHoldMs = 4000;
constexpr uint32_t kU184PowerCycleMs = 500;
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
    case UiPage::Compose:
        return "COMPOSE";
    case UiPage::Mesh:
        return "MESH";
    case UiPage::Settings:
        return "SETTINGS";
    }
    return "U184";
}

bool expectedRadioProfile()
{
    const auto &lora = u184.lora();
    return u184.configKnown() && lora.region == meshtastic_Config_LoRaConfig_RegionCode_CN && lora.channel_num == 36 &&
           lora.modem_preset == meshtastic_Config_LoRaConfig_ModemPreset_LONG_FAST;
}

void drawHeader()
{
    M5.Display.fillRect(0, 0, M5.Display.width(), 20, TFT_DARKCYAN);
    text(3, 5, "U184", TFT_WHITE, 1);
    text(34, 5, pageName(uiModel.page()), TFT_WHITE, 1);
    const char *state = u184.ready() ? "READY" : "SYNC";
    text(96, 5, state, u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    line(20, TFT_CYAN);
}

void drawFooter(const char *left, const char *right)
{
    const int16_t bottom = M5.Display.height() - 25;
    M5.Display.fillRect(0, bottom, M5.Display.width(), 25, TFT_DARKGREY);
    text(3, bottom + 3, left, TFT_WHITE, 1);
    text(3, bottom + 13, right, TFT_CYAN, 1);
}

void drawInbox()
{
    const bool hasMessage = strcmp(u184.latestText(), "No messages yet") != 0;
    text(4, 31, hasMessage ? "LATEST" : "WAITING", hasMessage ? TFT_GREEN : TFT_YELLOW, 1);
    text(4, 46, hasMessage ? u184.latestFrom() : "No mesh text received", TFT_CYAN, 1);
    line(60);
    wrappedText(4, 71, u184.latestText(), TFT_WHITE, 1, 7);
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A NEXT", "A hold USB  A+B REC");
}

void drawCompose()
{
    text(4, 31, "B sends broadcast", TFT_GREEN, 1);
    line(45);
    text(4, 61, kTemplates[uiModel.templateIndex()], TFT_WHITE, 2);
    text(4, 100, "Primary channel only", TFT_DARKGREY, 1);
    text(4, 116, u184.ready() ? "Ready to queue" : "Wait for sync", u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    text(4, 174, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A NEXT  B SEND", "B hold edit / A USB");
}

void drawMesh()
{
    char value[40] = {};
    snprintf(value, sizeof(value), "Nodes: %u", u184.nodeCount());
    text(4, 31, value, u184.ready() ? TFT_GREEN : TFT_YELLOW, 1);
    text(70, 31, expectedRadioProfile() ? "CN36 OK" : "CHECK RADIO", expectedRadioProfile() ? TFT_GREEN : TFT_ORANGE,
         1);
    line(45);
    snprintf(value, sizeof(value), "Ch: %s", u184.channelKnown() ? u184.primaryChannelName() : "unknown");
    text(4, 53, value, u184.channelKnown() ? TFT_CYAN : TFT_ORANGE, 1);
    snprintf(value, sizeof(value), "Key: %s", u184.channelKnown() ? u184.primaryPskFingerprint() : "--------");
    text(4, 65, value, TFT_DARKGREY, 1);
    if (u184.nodeCount() <= 1) {
        text(4, 80, "No remote node yet", TFT_YELLOW, 1);
        text(4, 94, "Reply proves link", TFT_DARKGREY, 1);
    }
    for (uint8_t i = 0; i < u184.nodeCount() && i < 8; ++i) {
        const U184Node *node = u184.node(i);
        if (node == nullptr) {
            continue;
        }
        snprintf(value, sizeof(value), "%c %s", node->isMine ? '*' : ' ', node->longName);
        text(4, 106 + i * 13, value, node->isMine ? TFT_CYAN : TFT_WHITE, 1);
    }
    text(4, 184, u184.lastStatus(), TFT_DARKGREY, 1);
    drawFooter("A NEXT  B SCAN", "A hold USB  A+B REC");
}

void drawSettings()
{
    text(4, 30, "CARDPUTER PROFILE", TFT_CYAN, 1);
    line(43);
    text(4, 55, "CN / channel 36", TFT_WHITE, 1);
    text(4, 69, "478.875 MHz", TFT_WHITE, 1);
    text(4, 83, "LongFast", TFT_WHITE, 1);
    text(4, 103, expectedRadioProfile() ? "LIVE: MATCH" : "LIVE: DIFFERENT",
         expectedRadioProfile() ? TFT_GREEN : TFT_ORANGE, 1);
    line(120);
    if (uiModel.profileArmed()) {
        text(4, 133, "ARMED", TFT_ORANGE, 2);
        text(4, 157, "B apply. U184 reboots.", TFT_ORANGE, 1);
        text(4, 171, "PSK unchanged.", TFT_DARKGREY, 1);
    } else {
        text(4, 135, "B hold arm profile", TFT_YELLOW, 1);
        text(4, 151, "No auto radio writes", TFT_DARKGREY, 1);
        text(4, 167, "USB: full config", TFT_DARKGREY, 1);
    }
    drawFooter("A NEXT", "B hold ARM / A USB");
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
        drawHeader();
        switch (uiModel.page()) {
        case UiPage::Inbox:
            drawInbox();
            break;
        case UiPage::Compose:
            drawCompose();
            break;
        case UiPage::Mesh:
            drawMesh();
            break;
        case UiPage::Settings:
            drawSettings();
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
    case UiAction::SendTemplate:
        u184.sendText(kTemplates[uiModel.templateIndex()]);
        break;
    case UiAction::RequestNodes:
        u184.requestNodes();
        break;
    case UiAction::ApplyCardputerProfile:
        u184.applyCardputerCn36Profile();
        break;
    case UiAction::OpenUsbBridge:
        enterRawBridge(Mode::Bridge);
        return;
    case UiAction::ArmCardputerProfile:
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
    Serial.printf("[U184] status=%s ready=%u nodes=%u lora=%u/%u preset=%u\n", u184.lastStatus(),
                  static_cast<unsigned>(u184.ready()), static_cast<unsigned>(u184.nodeCount()),
                  static_cast<unsigned>(lora.region), static_cast<unsigned>(lora.channel_num),
                  static_cast<unsigned>(lora.modem_preset));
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
            if (strcmp(debugCommand, "status") == 0) {
                printDebugStatus();
            } else if (strcmp(debugCommand, "nodes") == 0) {
                u184.requestNodes();
            } else if (strcmp(debugCommand, "send") == 0) {
                u184.sendText("U184 link check");
            } else {
                Serial.println("[U184] commands: status nodes send");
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
    M5.begin(config);
    M5.Display.setRotation(0);
    M5.Display.setTextWrap(false, false);
    Serial.begin(115200);

    // Port C is U184's only accessible reset path in this installation.
    M5.Power.setExtOutput(false);
    delay(kU184PowerCycleMs);
    M5.Power.setExtOutput(true);
    delay(kU184PowerCycleMs);

    enterUiMode();
    drawUi();
}

void loop()
{
    M5.update();
    handleButtons();
    if (mode == Mode::Ui) {
        const uint32_t now = millis();
        u184.loop(now);
        pollDebugCommand();
        reportDebugStatus(now);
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
