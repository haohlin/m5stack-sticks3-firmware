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

The 135×240 vertical UI is a black-box messenger. Its 14-pixel persistent top bar shows a bell, active/known remote-node count, U184 link state, and battery icon. Incoming text is rendered immediately, uses selected notification volume and original mobile-style tone pattern, and lights the bell until a conversation is opened. Local setup provides 5/25/50/75% brightness, quiet/soft/normal/loud notification volume, and five selectable tone patterns for send and receive.

Node discovery is automatic: one snapshot after boot, then background snapshots every 30 seconds; an unknown live sender triggers an immediate U184 NodeDB refresh. A snapshot is staged off-screen and only changes display after its complete node database differs. Node and chat lists show U184, U184-favorited nodes, then only other remotes active during last hour, with at most ten remote rows. Expired non-favourites stay in U184 NodeDB but do not clutter Stick UI. U184 is source of truth for favourite state, names, `last_heard`, and discovery. B tap in node detail sends U184's authenticated favourite/unfavourite Admin request, then refreshes NodeDB; Stick does not keep an independent favourite list. U184 preserves favourites when unreachable, so they remain visible. Node status says `DISCOVERED NODE`; last-seen uses compact relative `now`, minutes, hours, or days rather than an absolute date. There is no normal-UI refresh action.

Short A cycles root tabs: `Chats → Mesh → Radio → Wi-Fi`. Root Chats gives a current-message summary; B opens one scrollable chat list. That list puts the primary channel first and up to ten recent remote nodes below it. Each row shows its newest text preview. This avoids a separate node/channel navigation maze.

| View | A tap | B tap | A hold | B hold |
| --- | --- | --- | --- | --- |
| Root Chats | Next tab | Open combined chat list | — | — |
| Root Mesh | Next tab | Open node list | — | — |
| Root Radio | Next tab | Open local display/alert settings | — | — |
| Root Wi-Fi | Next tab | Open iPhone bridge menu | — | — |
| Wi-Fi menu | Start bridge / back | Next option | Back to root | — |
| Combined chat list | Open focused transcript | Scroll primary/node rows | Back to root | Fast scroll |
| Transcript | Open reply picker | Scroll message history, newest first | Back to chat list | Fast scroll |
| Reply picker | Send highlighted text | Next canned text | Cancel, preserve draft choice | Fast scroll |
| Node list | Open focused node detail | Scroll node rows | Back to root | Fast scroll |
| Node detail | Open primary/direct chat | Favorite/unfavorite remote node | Back to node list | — |

Selecting primary channel broadcasts; selecting a remote node sends direct text and requests acknowledgement. The reply picker has mesh and family phrases including `I love you`, `It's done`, and `Excuse me`. The transcript retains 32 messages in StickS3 RAM for current boot; it is not written to U184 or storage.

After 10 seconds without a button operation, display dims to 5%; after another 5 seconds, its backlight turns off. U184, Wi-Fi bridge, mesh receive, message history, and audio notifications continue. Press either button once to wake; that press and its release are consumed, so no row is selected and no message is sent.

## iPhone Wi-Fi bridge

Open root **Wi-Fi**, press **B**, then press **A** on `START IPHONE BRIDGE`.
StickS3 creates this offline WPA2 network:

| Item | Value |
| --- | --- |
| SSID | `StickS3-Mesh` |
| Password | `19961028` |
| TCP endpoint | `192.168.4.1:4403` |

Join that Wi-Fi network on iPhone. In Meshtastic iOS app, add a manual TCP
radio using host `192.168.4.1` and port `4403`. The TCP stream is raw
Meshtastic PhoneAPI bytes relayed directly to U184; iOS receives U184's real
identity, configuration, NodeDB, messages, and settings interface.

Bridge mode is exclusive: Stick standalone UI stops consuming U184 UART while
AP is active. It accepts one iPhone TCP client. A client disconnect returns
bridge to listening state; AP stays enabled for reconnects until Hold A exits
bridge mode and resumes complete U184 handshake. Anyone nearby who knows this
fixed password can control U184 while bridge mode runs; start it only when
needed.

Radio page displays live U184 region, channel, frequency, transmit power,
modem preset, RX gain, hop limit, primary-channel name, and a non-secret key
fingerprint. Configure radio/channel/MQTT/device settings in iPhone TCP bridge,
Web Serial, or CLI; Meshtastic saves accepted settings in U184 storage. A
StickS3 reboot or normal StickS3 reflash does not replace them. API acceptance
is not calibrated antenna-output measurement; an RF meter is required for that
claim.
Factory reset or full erase of U184 clears its stored settings.

Short-press A+B together opens raw USB bridge mode. It exposes U184 serial over
StickS3 USB CDC for Meshtastic Web Serial or CLI. Close that client before
holding A again to return to standalone mode. Hold A+B for three seconds instead
to enter guarded recovery bridge mode.

While standalone mode is active, its USB CDC developer console accepts `status`,
`nodes`, `send`, `restore-cn470-defaults`, `bridge`, `flash-bridge`,
`wifi-bridge`, and `cycle-u184` followed by Enter. `restore-cn470-defaults` deliberately writes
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
