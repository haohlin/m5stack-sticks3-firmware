# U184 StickS3 Host

M5StickS3 permanent UART host for an M5Stack Unit LoRaWAN-CN470 running experimental u184-cn470 Meshtastic target.

This is not a Cardputer ADV Launcher app. Build and install it as normal M5StickS3 PlatformIO image.

## Wiring

Use M5StickS3 Grove Custom port and U184 Port C with supplied cable:

| U184 Port C | StickS3 Grove Custom | Firmware role |
| --- | --- | --- |
| Black GND | Black GND | Common ground |
| Red 5 V | Red 5 V | StickS3 enables external 5 V output |
| Yellow UART_RX | Yellow GPIO9 | StickS3 TX |
| White UART_TX | White GPIO10 | StickS3 RX |

Firmware sets U184 link to 115200 8N1. Verify labels and voltage with official product wiring before powering either device.

## Build

~~~sh
cd apps/u184-stick-host
pio run -e m5stack-sticks3
~~~

PlatformIO has no official StickS3 board ID in espressif32 6.7.0, so this project uses its 8 MB ESP32-S3 DevKitC profile only for compiler and flash parameters. ARDUINO_M5STACK_STICKS3 selects M5Unified StickS3 runtime support.

## Operation

Boot opens passive USB bridge mode, so stock U184 RUI3 can be inventoried without unsolicited bytes. Hold A for 1.8 seconds to enter Meshtastic UI mode. There, tap A selects one of six canned messages; tap B queues it on primary channel. Hold B rotates send, received-message, and mesh-status pages.

Hold A for 1.8 seconds switches UI and USB bridge mode. Bridge mode exposes raw U184 serial over StickS3 USB CDC. Use Meshtastic Web Serial or CLI from Mac; close host client before returning to UI mode.

Hold both buttons for three seconds opens recovery bridge mode. It forwards raw UART and sends no bytes until B is held for four seconds; that action writes AT+BOOT for stock RUI3 recovery. Do not use it when U184 runs Meshtastic. App never flashes, erases, or changes U184 configuration by itself. Each StickS3 boot power-cycles Port C for 500 ms, providing cable-only U184 reset recovery.

## Dependencies

- M5Stack M5Unified
- Meshtastic Meshtastic-arduino at 04af41a679bef05acc36e50afd769ba08b4a457c

Meshtastic-arduino is GPL-3.0 licensed. This source is GPL-3.0-or-later.
