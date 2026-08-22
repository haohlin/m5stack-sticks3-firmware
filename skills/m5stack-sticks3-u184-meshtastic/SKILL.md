---
name: m5stack-sticks3-u184-meshtastic
description: Build, flash, diagnose, or recover the M5StickS3 portrait Meshtastic host and U184-CN470 radio. Requires MAC-based identity preflight before any hardware operation; excludes Cardputer ADV.
---

# M5StickS3 U184 Meshtastic development

Use repository root. Stick host source is `meshtastic/`; U184 firmware is the
`meshtastic-firmware` submodule pinned to `feature/u184-cn470-22dbm` in the
public Meshtastic fork.

Read [device identity gate](references/device-identity-gate.md) before any
serial, bridge, verification, reset, or flash action. It is mandatory even
when a user supplied a `/dev/cu.usbmodem*` path.

Read [validated U184 recovery](references/validated-u184-recovery.md) before
deploying U184 firmware or changing its recovery transport.

## Normal workflow

1. Initialize submodule: `git submodule update --init --recursive`.
2. Build Stick only: `tools/build-stick.sh`.
3. Run host UI/profile test: `tools/test-ui.sh`.
4. Complete identity preflight for `stick_s3_u184`; obtain its port only from
   that successful MAC match.
5. Flash the resolved Stick USB CDC port:
   `tools/flash-stick.sh <resolved-stick-port>`.
6. Verify U184 without radio setting changes on that same resolved Stick port:
   `tools/verify-u184.sh <resolved-stick-port>`.

Use M5StickS3 display and Meshtastic phone app for normal mesh/message proof.
USB scripts supply reproducible build, configuration, and recovery evidence.

## U184 firmware deployment

From running U184 Meshtastic and normal Stick UI, after accepted
`stick_s3_u184` identity preflight:

```sh
tools/deploy-u184.sh <resolved-stick-port>
```

Require `U184_BUILD_OK`, `RUI_DFU_REQUEST_SENT`,
`RAK_OFFICIAL_TRANSFER_COMPLETE`, `U184_DEPLOY_TRANSFER_OK`, and
`STICK_UI_RESTORED`. Then run `verify-u184.sh` and, before calling profile
persistent, `verify-u184.sh /dev/cu.usbmodemXXXX --power-cycle`.

Use only RAK's official `uploader_ymodem.py`. The fork checks RAK archive MD5;
local adapter only paces writes for Stick UART. No custom YMODEM sender exists
in this repository.

## Safety boundaries

- RUI accepts app-only `.bin`, max `200704` bytes. Never send STM32 `.hex`.
- A port alias, firmware banner, or remembered device is never sufficient for
  hardware identity. Unknown or mismatched MAC blocks all device actions.
- Cardputer ADV is a separate role and repository. Never use this skill's
  Stick/U184 commands, image, or bridge against it.
- `flash-bridge` is byte-transparent and returns to UI after idle. No serial
  monitor may own USB CDC during transfer.
- Prove `Boot Mode`, `RUI_BOOT_*`, and RAK `AT not support.` before recovery
  resume. If absent after U184 power cycle, stop software retries: Port C
  cannot assert BOOT0/SWD.
- Fixed profile: CN code `4`, LongFast preset `0`, `478.875 MHz`, `22 dBm`,
  RX boost, hops `7`, primary `mesh-HZW`. Never print channel key.
- Configured 22 dBm is not calibrated antenna-output proof.

## Releases

Keep no CI. Before public release run `tools/release-check.sh`, flash candidate
Stick physically, verify U184 persistence, create annotated `vX.Y.Z` tag, then
attach Stick `.bin` and SHA-256 to GitHub Release.
