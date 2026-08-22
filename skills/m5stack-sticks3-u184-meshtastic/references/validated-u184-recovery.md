# Validated U184 recovery and deployment

Use U184 only through M5StickS3 Port C. This document covers final, proved
transport; it deliberately excludes historical custom-YMODEM experiments.

## Normal deploy

Start with U184 running Meshtastic and Stick in UI mode. Then run:

```sh
tools/deploy-u184.sh <accepted-stick-port>
```

The U184 fork verifies target files, source-defined 22 dBm CN capability,
application-image size at most 200704 bytes, SHA-256, Meshtastic Admin DFU
request, official RAK uploader archive MD5, full upload completion, and Stick
UI return.

Required markers:

```text
U184_SOURCE_OK
U184_BUILD_OK ... power=22
RUI_DFU_REQUEST_SENT
RAK_OFFICIAL_TRANSFER_COMPLETE
U184_DEPLOY_TRANSFER_OK
STICK_UI_RESTORED
```

Do not substitute RUI `AT+BOOT` while Meshtastic is running: the U184 target
uses authenticated Meshtastic Admin request to arm resident RUI boot mode.

## Bootloader-resume recovery

Use only after U184 power-cycle/raw bridge proves all three facts:

```text
Boot Mode
RUI_BOOT_...
AT not support.
```

The last response is RAK uploader's exact paced `at+` probe. It proves the
resident RUI bootloader is responsive. Then run from submodule:

```sh
python tools/u184-build-deploy.py \
  --resume-rui --stick-host-ui --port <accepted-stick-port>
```

`--resume-rui` power-cycles U184, restarts partial receive state, enters
temporary `flash-bridge`, and delegates the entire YMODEM protocol to RAK's
official `uploader_ymodem.py`.

If no boot proof appears after explicit power cycle, stop software retries.
Stick Port C cannot assert STM32 BOOT0/SWD or rebuild a missing RUI bootloader.
That case needs physical recovery hardware.

## Transport invariants

- Upload app-only `.bin`, never STM32 full-image `.hex`.
- Maximum RUI UART image: 200704 bytes.
- `flash-bridge` forwards arbitrary bytes uninspected in both directions and
  returns to UI after inactivity. Never connect a serial monitor/Web Serial
  client while an uploader owns USB CDC.
- RAK official source owns boot detection, YMODEM framing, retries, EOT, and
  trailer. Local adapter only paces writes greater than 64 bytes at 10 ms.
- `Start firmware upgrade...` can precede bootloader `C`; treat it as boot text.
  Only `RAK_OFFICIAL_TRANSFER_COMPLETE` proves upload.

## Post-flash proof

Default verifier changes neither configuration nor RF state:

```sh
tools/verify-u184.sh <accepted-stick-port>
```

Persistence verifier performs U184 power cycle, then requires fresh host and
serial API evidence:

```sh
tools/verify-u184.sh <accepted-stick-port> --power-cycle
```

Expected proof is a complete U184 configuration/channel snapshot before and
after the power cycle, with the two snapshots equal. Its values are the
configuration saved in U184. If the operator explicitly used
`restore-cn470-defaults`, they are CN region code `4`, channel `0`, LongFast
preset `0`, frequency override `478.875`, transmit power `22`, RX boost, hop
limit `7`, primary `mesh-HZW`, and a one-byte PSK. Never print the PSK;
fingerprint and length are safe diagnostic output.

Queue acceptance proves local submission. Peer-visible receive proves RF
reception. A fresh peer reply proves two-way mesh. API `tx_power=22` proves
accepted radio configuration, not calibrated antenna radiation.

## Failure handling

| Symptom | Correct action |
| --- | --- |
| Cancel near YMODEM block 50/51 | Reflash Stick host containing byte-transparent `flash-bridge`; power-cycle U184; prove bootloader; use RAK wrapper. Do not retry a custom sender. |
| Upload marker but no valid runtime | Do not call deploy successful. Re-prove bootloader, resume official deploy, then run verifier. |
| Saved configuration differs after reboot | Stop RF testing. Inspect the U184 configuration change, then require power-cycle verifier success. |
| USB CDC busy | Close console and browser Web Serial. Exactly one client may own Stick port. |
