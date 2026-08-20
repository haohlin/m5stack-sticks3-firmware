// SPDX-License-Identifier: GPL-3.0-or-later

#include <M5Unified.h>
#include <Meshtastic.h>

namespace {

constexpr int8_t kU184RxPin = 10;
constexpr int8_t kU184TxPin = 9;
constexpr uint32_t kU184Baud = 115200;
constexpr uint32_t kModeHoldMs = 1800;
constexpr uint32_t kRecoveryModeHoldMs = 3000;
constexpr uint32_t kRecoveryBootHoldMs = 4000;
constexpr uint32_t kNodeReportIntervalMs = 30000;
constexpr uint32_t kNodeReportTimeoutMs = 12000;
constexpr uint32_t kU184PowerCycleMs = 500;
constexpr size_t kBridgeBurst = 192;

constexpr const char *kTemplates[] = {
    "OK", "Received", "On my way", "Need help", "Please reply", "Range test",
};

enum class Mode : uint8_t { Ui, Bridge, Recovery };

struct UiState {
    bool connected = false;
    bool requestingNodes = false;
    uint16_t nodeCount = 0;
    uint8_t selectedTemplate = 0;
    uint8_t page = 0;
    uint32_t lastNodeReportMs = 0;
    uint32_t nodeReportStartedMs = 0;
    char localName[26] = "Unknown";
    char latestText[96] = "No messages";
    char latestFrom[12] = "";
    char lastResult[32] = "Starting";
};

Mode mode = Mode::Bridge;
UiState ui;
bool modeHoldFired = false;
bool recoveryModeHoldFired = false;
bool recoveryBootHoldFired = false;
bool pageHoldFired = false;
bool displayDirty = true;

void copyText(char *destination, size_t size, const char *source)
{
    if (source == nullptr) {
        destination[0] = '\0';
        return;
    }
    snprintf(destination, size, "%s", source);
}

void drawLine(int16_t y, const char *value, uint16_t color = TFT_WHITE)
{
    M5.Display.setTextColor(color, TFT_BLACK);
    M5.Display.setCursor(2, y);
    M5.Display.print(value);
}

const char *modeName()
{
    switch (mode) {
    case Mode::Ui:
        return "UI";
    case Mode::Bridge:
        return "USB BRIDGE";
    case Mode::Recovery:
        return "RECOVERY";
    }
    return "UNKNOWN";
}

void drawUi()
{
    M5.Display.fillScreen(TFT_BLACK);
    displayDirty = false;
    M5.Display.setTextSize(1);
    M5.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5.Display.setCursor(2, 2);
    M5.Display.printf("U184 host  %s", modeName());

    if (mode == Mode::Bridge) {
        drawLine(26, "Mac USB CDC <-> U184 UART", TFT_GREEN);
        drawLine(44, "Web Serial / CLI config ready");
        drawLine(62, "Hold A: return to UI", TFT_YELLOW);
        drawLine(80, "Close host client before mode switch", TFT_ORANGE);
        return;
    }

    if (mode == Mode::Recovery) {
        drawLine(26, "Raw bridge ready: no bytes sent", TFT_GREEN);
        drawLine(44, "Use only with stock RUI3 U184", TFT_YELLOW);
        drawLine(62, "Hold B 4s: send AT+BOOT", TFT_ORANGE);
        drawLine(80, "Tap A: return to USB bridge");
        return;
    }

    if (ui.page == 0) {
        M5.Display.setTextColor(ui.connected ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
        M5.Display.setCursor(2, 22);
        M5.Display.printf("%s  nodes:%u", ui.connected ? "CONNECTED" : "SYNCING", ui.nodeCount);
        drawLine(40, ui.localName, TFT_CYAN);
        M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5.Display.setCursor(2, 58);
        M5.Display.printf("A pick: %s", kTemplates[ui.selectedTemplate]);
        M5.Display.setCursor(2, 76);
        M5.Display.printf("B send  last: %s", ui.lastResult);
        drawLine(102, "Hold B: messages/status", TFT_DARKGREY);
        drawLine(118, "Hold A: USB bridge", TFT_DARKGREY);
        return;
    }

    if (ui.page == 1) {
        M5.Display.setTextColor(TFT_GREEN, TFT_BLACK);
        M5.Display.setCursor(2, 24);
        M5.Display.printf("From %s", ui.latestFrom[0] ? ui.latestFrom : "mesh");
        drawLine(42, ui.latestText);
        drawLine(100, "Hold B: node status", TFT_DARKGREY);
        return;
    }

    M5.Display.setTextColor(ui.connected ? TFT_GREEN : TFT_YELLOW, TFT_BLACK);
    M5.Display.setCursor(2, 24);
    M5.Display.printf("State: %s", ui.connected ? "connected" : "waiting for sync");
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.setCursor(2, 42);
    M5.Display.printf("Nodes: %u", ui.nodeCount);
    M5.Display.setCursor(2, 60);
    M5.Display.printf("Report: %s", ui.requestingNodes ? "running" : "idle");
    drawLine(100, "Hold B: send screen", TFT_DARKGREY);
}

void onTextMessage(uint32_t from, uint32_t, uint8_t, const char *text)
{
    snprintf(ui.latestFrom, sizeof(ui.latestFrom), "!%08lx", static_cast<unsigned long>(from));
    copyText(ui.latestText, sizeof(ui.latestText), text);
    ui.page = 1;
    displayDirty = true;
}

void onNodeReport(mt_node_t *node, mt_nr_progress_t progress)
{
    if (progress == MT_NR_IN_PROGRESS && node != nullptr) {
        ++ui.nodeCount;
        if (node->is_mine) {
            copyText(ui.localName, sizeof(ui.localName), node->long_name);
        }
        displayDirty = true;
        return;
    }

    ui.requestingNodes = false;
    ui.connected = progress == MT_NR_DONE;
    copyText(ui.lastResult, sizeof(ui.lastResult), ui.connected ? "sync complete" : "sync failed");
    displayDirty = true;
}

void requestNodeReport(uint32_t now)
{
    if (ui.requestingNodes) {
        if (static_cast<uint32_t>(now - ui.nodeReportStartedMs) < kNodeReportTimeoutMs) {
            return;
        }
        ui.requestingNodes = false;
        copyText(ui.lastResult, sizeof(ui.lastResult), "sync timeout");
        displayDirty = true;
    }

    if (static_cast<uint32_t>(now - ui.lastNodeReportMs) < kNodeReportIntervalMs) {
        return;
    }

    ui.nodeCount = 0;
    ui.requestingNodes = mt_request_node_report(onNodeReport);
    ui.lastNodeReportMs = now;
    ui.nodeReportStartedMs = now;
    if (!ui.requestingNodes) {
        copyText(ui.lastResult, sizeof(ui.lastResult), "node request failed");
    }
    displayDirty = true;
}

void enterUiMode()
{
    mode = Mode::Ui;
    ui.connected = false;
    ui.requestingNodes = false;
    ui.lastNodeReportMs = millis() - kNodeReportIntervalMs;
    mt_serial_init(kU184RxPin, kU184TxPin, kU184Baud);
    set_text_message_callback(onTextMessage);
    copyText(ui.lastResult, sizeof(ui.lastResult), "connecting");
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
    size_t sent = 0;
    while (Serial.available() && sent++ < kBridgeBurst) {
        Serial1.write(static_cast<uint8_t>(Serial.read()));
    }

    sent = 0;
    while (Serial1.available() && sent++ < kBridgeBurst) {
        Serial.write(static_cast<uint8_t>(Serial1.read()));
    }
}

void sendSelectedTemplate()
{
    if (!ui.connected) {
        copyText(ui.lastResult, sizeof(ui.lastResult), "not connected");
        displayDirty = true;
        return;
    }

    const bool sent = mt_send_text(kTemplates[ui.selectedTemplate]);
    copyText(ui.lastResult, sizeof(ui.lastResult), sent ? "queued" : "send failed");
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

    if (aActive && !bActive && !modeHoldFired && M5.BtnA.pressedFor(kModeHoldMs)) {
        modeHoldFired = true;
        if (mode == Mode::Ui) {
            enterRawBridge(Mode::Bridge);
        } else {
            enterUiMode();
        }
        return;
    }
    if (!aActive) {
        modeHoldFired = false;
    }

    if (mode != Mode::Ui) {
        return;
    }

    const bool pageHoldWasFired = pageHoldFired;
    if (bActive && !pageHoldFired && M5.BtnB.pressedFor(kModeHoldMs)) {
        pageHoldFired = true;
        ui.page = static_cast<uint8_t>((ui.page + 1) % 3);
        displayDirty = true;
    }

    if (M5.BtnA.wasClicked() && !modeHoldFired) {
        ui.selectedTemplate =
            static_cast<uint8_t>((ui.selectedTemplate + 1) % (sizeof(kTemplates) / sizeof(kTemplates[0])));
        displayDirty = true;
    }
    if (M5.BtnB.wasClicked() && !pageHoldWasFired && !pageHoldFired) {
        sendSelectedTemplate();
    }
    if (!bActive) {
        pageHoldFired = false;
    }
}

} // namespace

void setup()
{
    auto config = M5.config();
    config.clear_display = true;
    M5.begin(config);
    M5.Display.setRotation(3);
    M5.Display.setTextWrap(true, false);
    // Port C is U184's only accessible reset path in this installation.
    // Make every StickS3 reboot a deterministic U184 power cycle.
    M5.Power.setExtOutput(false);
    delay(kU184PowerCycleMs);
    M5.Power.setExtOutput(true);
    delay(kU184PowerCycleMs);
    Serial.begin(115200);
    enterRawBridge(Mode::Bridge);
    drawUi();
}

void loop()
{
    M5.update();
    handleButtons();

    const uint32_t now = millis();
    if (mode == Mode::Ui) {
        if (mt_loop(now)) {
            requestNodeReport(now);
        }
    } else {
        pumpBridge();
    }

    if (displayDirty) {
        drawUi();
    }
}
