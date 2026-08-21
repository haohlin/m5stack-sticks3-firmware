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

The 135×240 vertical UI is a black-box messenger. Its status bar always shows unread incoming text (`U`), discovered/active remote-node count (`N`), battery percentage (`B`), and U184 connection state. Incoming text plays a short low-volume speaker chime.

At root level, short A cycles `Inbox → Nodes → Radio`. In every nested view, short A returns one level. Long A opens the USB developer bridge.

| Page | Display | B tap | B hold |
| --- | --- | --- | --- |
| Inbox | Primary-channel history | Next primary message | Read message |
| Nodes | Primary channel, then each known remote node | Next target | Open target |
| Target | View messages or send canned text | Next action | Select action |
| Canned text | Six fixed texts | Next text | Send selected text |
| Radio | Locked compiled profile | — | — |

Selecting the primary channel sends a broadcast. Selecting a remote node sends a direct message and requests an acknowledgement. Message history stays in StickS3 RAM for the current boot; it is not written to U184 or storage.

The compiled profile is `CN`, slot `0`, frequency override `478.875 MHz`, `LongFast`, RX boosted gain, hop limit `7`, primary `mesh-HZW` with default key byte `0x01`, and **19 dBm** transmit power. U184-CN470 hardware is rated for 22 dBm, but Meshtastic's CN regional profile clamps unlicensed runtime power to 19 dBm; 19 dBm is therefore the real locked on-air value. The normal UI cannot change this profile.

Hold A for 1.8 seconds opens raw USB bridge mode. It exposes U184 serial over StickS3 USB CDC for Meshtastic Web Serial or CLI. This is the only supported route for future developer configuration changes. Close that client before holding A again to return to standalone mode.

While standalone mode is active, its USB CDC developer console accepts `status`, `nodes`, `send`, `apply-profile`, and `cycle-u184` followed by Enter. `apply-profile` writes locked compiled profile. It is a developer recovery/configuration action, not exposed in normal UI.

`status` reports the U184 firmware version, hardware-model enum, LoRa region/channel/preset, primary-channel name, and an eight-hex-digit FNV fingerprint plus byte length of the primary PSK. It never prints the PSK. Two nodes must use the same primary-channel name and PSK to exchange messages; matching only `478.875 MHz` is insufficient.

Hold both buttons for three seconds opens recovery bridge mode. It forwards raw UART and sends no bytes until B is held for four seconds; that action writes `AT+BOOT` for a running stock RUI app only. Do not use it when U184 runs Meshtastic. A failed Meshtastic app cannot be forced into RUI with Port C alone; follow the separate U184 recovery flow rather than blindly sending bytes.

## Dependencies

- M5Stack M5Unified
- Meshtastic Meshtastic-arduino at 04af41a679bef05acc36e50afd769ba08b4a457c

Meshtastic-arduino is GPL-3.0 licensed. This source is GPL-3.0-or-later.
