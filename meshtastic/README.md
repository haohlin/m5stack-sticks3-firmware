# U184 StickS3 Host

M5StickS3 permanent UART host for an M5Stack Unit LoRaWAN-CN470 running experimental u184-cn470 Meshtastic target.

This is not a Cardputer ADV Launcher app. Build and install it as a normal
M5StickS3 PlatformIO image.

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
cd meshtastic
pio run -e m5stack-sticks3
~~~

PlatformIO has no official StickS3 board ID in espressif32 6.7.0, so this project uses its 8 MB ESP32-S3 DevKitC profile only for compiler and flash parameters. ARDUINO_M5STACK_STICKS3 selects M5Unified StickS3 runtime support.

## Operation

Boot opens portrait standalone mode. It power-cycles U184 Port C, retries Meshtastic's two-stage PhoneAPI handshake until a complete configuration snapshot arrives, then obtains an in-memory Admin session key. It does not print or persist that key. U184 is configuration authority: StickS3 reads and displays its saved LoRa/channel state after every handshake and never rewrites it automatically.

The 135×240 vertical UI is a black-box messenger. Its 14-pixel persistent top bar shows a bell, active/known remote-node count, U184 link state, and battery icon. Incoming text is rendered immediately, plays a short low-volume speaker chime, and lights the bell until a conversation is opened.

Node discovery is automatic: one snapshot after boot, then background snapshots every 30 seconds. A snapshot is staged off-screen and only changes the display after its complete node database differs. Node and chat lists show U184, saved favorites, then current remote nodes, with at most ten remote rows. A favorite remains visible even when absent from U184's NodeDB or unheard for longer than one hour; its last resolved Meshtastic long/short name is retained locally on StickS3. B tap in that node's detail toggles favorite state. Favorites survive a reboot and normal `flash-stick.sh` update because they live in StickS3 NVS; a full StickS3 NVS/factory erase clears them. There is no normal-UI refresh action.

Short A cycles root tabs: `Chats → Mesh → Radio`. Root Chats gives a current-message summary; B opens one scrollable chat list. That list puts the primary channel first and up to ten recent remote nodes below it. Each row shows its newest text preview. This avoids a separate node/channel navigation maze.

| View | A tap | B tap | A hold | B hold |
| --- | --- | --- | --- | --- |
| Root Chats | Next tab | Open combined chat list | USB bridge | — |
| Root Mesh | Next tab | Open node list | USB bridge | — |
| Root Radio | Next tab | — | USB bridge | — |
| Combined chat list | Open focused transcript | Scroll primary/node rows | Back to root | Fast scroll |
| Transcript | Open reply picker | Scroll message history, newest first | Back to chat list | Fast scroll |
| Reply picker | Send highlighted text | Next canned text | Cancel, preserve draft choice | Fast scroll |
| Node list | Open focused node detail | Scroll node rows | Back to root | Fast scroll |
| Node detail | Open primary/direct chat | Favorite/unfavorite remote node | Back to node list | — |

Selecting primary channel broadcasts; selecting a remote node sends direct text and requests acknowledgement. The transcript retains 32 messages in StickS3 RAM for current boot; it is not written to U184 or storage.

Radio page displays live U184 region, channel, frequency, transmit power,
modem preset, RX gain, hop limit, primary-channel name, and a non-secret key
fingerprint. Configure radio/channel/MQTT/device settings in Web Serial or
CLI; Meshtastic saves accepted settings in U184 storage. A StickS3 reboot or
normal StickS3 reflash does not replace them. API acceptance is not calibrated
antenna-output measurement; an RF meter is required for that claim.
Factory reset or full erase of U184 clears its stored settings.

Hold A for 1 second on any root tab opens raw USB bridge mode. It exposes U184 serial over StickS3 USB CDC for Meshtastic Web Serial or CLI. This is the only supported route for future developer configuration changes. Close that client before holding A again to return to standalone mode.

While standalone mode is active, its USB CDC developer console accepts `status`,
`nodes`, `send`, `restore-cn470-defaults`, `bridge`, `flash-bridge`, and
`cycle-u184` followed by Enter. `restore-cn470-defaults` deliberately writes
the CN470 recovery values: CN, slot 0, 478.875 MHz, 22 dBm, LongFast, RX boost,
hop limit 7, `mesh-HZW`, default key byte `0x01`, and primary MQTT
uplink/downlink enabled. It is destructive to those settings and is never run
automatically. `bridge` opens manual USB-to-U184 UART mode. `flash-bridge` is
the binary-transparent, temporary bridge used by the official RAK sender and
returns to host UI after transfer idle. These are developer actions, not normal
UI controls.

`status` reports U184 readiness, configuration/channel receipt, firmware version,
hardware-model enum, live LoRa values, primary-channel name, and an
eight-hex-digit FNV fingerprint plus byte length of the primary PSK. It never
prints the PSK. Two nodes must use the same primary-channel name and PSK to
exchange messages.

Hold both buttons for three seconds opens recovery bridge mode. It forwards raw UART and sends no bytes until B is held for four seconds; that action writes `AT+BOOT` for a running stock RUI app only. Do not use it when U184 runs Meshtastic. A failed Meshtastic app cannot be forced into RUI with Port C alone; follow the separate U184 recovery flow rather than blindly sending bytes.

## Dependencies

- M5Stack M5Unified
- Meshtastic Meshtastic-arduino at 04af41a679bef05acc36e50afd769ba08b4a457c

Meshtastic-arduino is GPL-3.0 licensed. This source is GPL-3.0-or-later.
