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

Boot opens portrait standalone mode. It power-cycles U184 Port C, performs Meshtastic's two-stage PhoneAPI handshake, reads the local node database and LoRa configuration, then obtains an in-memory Admin session key. It does not print or persist that key.

The 135×240 vertical UI has four pages:

| Page | Display | A tap | B tap | B hold |
| --- | --- | --- | --- | --- |
| Inbox | Latest received text | Next page | — | — |
| Compose | Selected quick message | Next page | Queue broadcast on primary channel | Select next message |
| Mesh | Local database, peer names, primary channel name, and non-secret PSK fingerprint | Next page | Refresh node database | — |
| Settings | Current LoRa state and Cardputer profile | Next page | Apply armed profile | Arm/disarm profile |

The only profile this UI writes is `CN`, `channel_num 36`, `LongFast`: effective frequency `478.875 MHz`, matching the configured Cardputer ADV. Applying requires B hold, then a separate B tap. The write preserves the existing primary-channel name and PSK, so it cannot silently join a different mesh. U184 normally reboots after this single LoRa config write.

Hold A for 1.8 seconds opens raw USB bridge mode. It exposes U184 serial over StickS3 USB CDC for Meshtastic Web Serial or CLI, including full owner/channel/module configuration that cannot be safely entered with two hardware buttons. Close that client before holding A again to return to standalone mode.

While standalone mode is active, its USB CDC debug console accepts only `status`, `nodes`, and `send` followed by Enter. `send` queues the fixed broadcast `U184 link check`; it cannot edit configuration or keys. This exists for direct-cable development when physical buttons are inaccessible.

`status` reports the U184 firmware version, hardware-model enum, LoRa region/channel/preset, primary-channel name, and an eight-hex-digit FNV fingerprint plus byte length of the primary PSK. It never prints the PSK. Two nodes must use the same primary-channel name and PSK to exchange messages; matching only `478.875 MHz` is insufficient.

Hold both buttons for three seconds opens recovery bridge mode. It forwards raw UART and sends no bytes until B is held for four seconds; that action writes `AT+BOOT` for a running stock RUI app only. Do not use it when U184 runs Meshtastic. A failed Meshtastic app cannot be forced into RUI with Port C alone; follow the separate U184 recovery flow rather than blindly sending bytes.

## Dependencies

- M5Stack M5Unified
- Meshtastic Meshtastic-arduino at 04af41a679bef05acc36e50afd769ba08b4a457c

Meshtastic-arduino is GPL-3.0 licensed. This source is GPL-3.0-or-later.
