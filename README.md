# M5StickS3 Meshtastic Host

> Portrait, two-button Meshtastic companion for M5StickS3 + M5Stack Unit
> LoRaWAN-CN470 (U184 / RAK3172-E).

**Version `0.1.0` · public hardware firmware · no CI by design**

```mermaid
flowchart LR
    mac[Mac development host] -->|USB CDC| stick[M5StickS3<br/>portrait host UI]
    stick -->|Port C UART, 115200 8N1| u184[U184 / RAK3172-E<br/>Meshtastic node]
    u184 <-->|LoRa configured on U184| mesh[Meshtastic peers]
    phone[Meshtastic iPhone app] <-->|Wi-Fi TCP 4403| stick
```

## What lives here

| Path | Purpose |
| --- | --- |
| [`meshtastic/`](meshtastic) | Standalone M5StickS3 firmware: portrait UI, PhoneAPI host, message/node views, transparent flash bridge. |
| [`meshtastic-firmware/`](meshtastic-firmware) | Git submodule pinned to public fork of official Meshtastic firmware with U184-CN470 changes. |
| [`tools/`](tools) | Deterministic build, Stick upload, U184 deploy, verification, and release gate scripts. |
| [`skills/`](skills) | Reusable Codex/agent development skill. |

This repository contains no Cardputer ADV app, Launcher contract, or Cardputer
collection tooling. Those remain in `m5stack-cardputer-adv-firmware`.

## Fast path

```sh
git clone --recurse-submodules https://github.com/haohlin/m5stack-sticks3-firmware.git
cd m5stack-sticks3-firmware
tools/test-ui.sh
tools/build-stick.sh
# First perform the physical-cable/display confirmation described in
# skills/m5stack-sticks3-u184-meshtastic/references/device-identity-gate.md.
tools/verify-device-identity.py --inspect-port --port /dev/cu.usbmodemXXXX
# After that confirmation is recorded in the private registry:
tools/flash-stick.sh <accepted-stick-port>
tools/verify-u184.sh <accepted-stick-port> --power-cycle
```

Use `tools/deploy-u184.sh <accepted-stick-port>` only to deliberately build and
flash U184 firmware through StickS3. Every hardware wrapper rejects an
unregistered or mismatched physical device before opening its port. It uses
RAK's official sender; it is not a custom YMODEM implementation.

## Device experience

- Persistent compact status bar: battery, connection, active/known node count,
  unread-text bell.
- Portrait chats, node list/details, and live U184 radio state; no refresh flicker.
- A: `Chats → Mesh → Radio → Wi-Fi` tabs/enter. B: contextual scroll/action.
  Hold A: return. Hold B: fast scroll. Short A+B: normal USB bridge; hold A+B
  three seconds: guarded RUI recovery. See [`meshtastic/README.md`](meshtastic/README.md).
- Wi-Fi page starts an offline WPA2 AP (`StickS3-Mesh`, password `19961028`)
  and one raw Meshtastic TCP session at `192.168.4.1:4403`. iPhone controls
  U184 directly over that session. AP stays enabled across iPhone TCP
  reconnects until Hold A exits Wi-Fi bridge mode.
- U184 owns radio/channel/MQTT configuration. Web Serial or CLI changes persist
  in U184 storage; StickS3 reads and displays them without rewriting defaults.
- Chat/node pickers keep U184 favourites plus non-favourites active within the
  last hour. Node ages use compact relative time; offline favourites remain.
- Display settings provide 5/25/50/75% brightness, notification volume, five
  original mobile-style tone patterns, and 23 canned replies. Screen dims
  after 10 seconds, turns backlight off five seconds later; first button press
  wakes only.
- `restore-cn470-defaults` is an explicit developer recovery command, never a
  boot or reconnect action.

## Source provenance

`meshtastic-firmware` is a submodule of
[haohlin/firmware](https://github.com/haohlin/firmware), a fork of
[meshtastic/firmware](https://github.com/meshtastic/firmware). Its
`feature/u184-cn470-22dbm` branch is rebased on upstream `develop` and carries
only U184 target, profile, and official-RAK deployment changes.

M5Unified and Meshtastic-Arduino remain official PlatformIO dependencies; their
source is fetched from declared upstream repositories, never copied into this
repository. RAK distributes `uploader_ymodem.py` as an official Board Manager
archive rather than a Git source repository, so U184 fork downloads it by
official URL and verifies declared MD5 before use.

## Proof levels

Build success proves code. U184 API readback proves accepted configuration.
Queue success proves local enqueue. Peer-visible receive plus fresh reply prove
two-way LoRa. Configured transmit power is not calibrated radiated-power proof.

## Releases

Read [VERSIONING.md](VERSIONING.md). No CI intentionally: each release needs
physical StickS3 and U184 verification. Release artifact is StickS3
`firmware.bin` plus SHA-256; U184 binary remains built/reproducible from its
pinned Meshtastic fork.

## License

The firmware remains under [GPL-3.0-or-later](LICENSE). Haohan Lin licenses
his independent design work, including the standalone UI preview, under
[MITNC-1.0](MITNC-1.0.txt).
