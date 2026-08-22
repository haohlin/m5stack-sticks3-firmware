# Device identity gate

This repository controls a M5StickS3 host and U184 radio. A Cardputer ADV can
present the same macOS USB CDC naming pattern and uses an ESP32-S3 too. A port
name cannot distinguish them. This gate is mandatory before every hardware
operation, including apparently read-only verification, because bridge and
power-cycle commands change device state.

## Private enrollment

Maintain this untracked local registry:

```text
~/.config/m5stack-sticks3-firmware/device-identities.json
```

Each role used by an operation needs an independent physical confirmation. A
StickS3-only workflow need not invent or enroll a Cardputer record.

```json
{
  "version": 1,
  "roles": {
    "stick_s3_u184": {
      "esp32s3_mac": "lowercase-12-hex",
      "usb_location": "operator-confirmed USB topology path",
      "confirmed_at": "ISO-8601 timestamp"
    },
    "cardputer_adv": {
      "esp32s3_mac": "lowercase-12-hex",
      "usb_location": "operator-confirmed USB topology path",
      "confirmed_at": "ISO-8601 timestamp"
    }
  }
}
```

MAC values, USB topology, and confirmation details are local equipment data.
Do not commit or otherwise publish them. The registry starts empty. An empty
or stale entry must block the operation.

Enrollment requires operator physical confirmation, not firmware inference:

1. Close every browser/CLI/monitor owning either USB CDC port.
2. List candidate ports and probe one ESP32-S3 MAC at a time without erase,
   upload, reset-to-bootloader, config write, bridge entry, or U184 power
   action.
3. Operator identifies device by physically tracing its cable and its display.
4. Unplug/replug same physical device. Confirm same MAC is removed and returns
   at expected USB location.
5. Operator approves writing only that role/MAC record locally.

Never enroll from a running application banner: a prior wrong flash can make a
Cardputer identify as a Stick host.

### Exact non-writing enrollment sequence

For each displayed candidate, run this command separately:

```sh
tools/verify-device-identity.py --inspect-port --port /dev/cu.usbmodemXXXX
```

It uses macOS I/O Registry metadata to map that port to the parent USB
device's ESP32-S3 MAC and USB location. It checks that the port has no owner;
it never opens the serial data stream, resets the ESP32-S3, enters a bridge,
or writes a configuration. With the operator watching the physical cable and
display:

1. Note `observed_mac` and `observed_usb_location`.
2. Unplug the confirmed device and prove those values disappear.
3. Reconnect it and prove the same values return.
4. Only then manually create or update its private registry record. Do not
   add a record for a device identified only by its running firmware.

The checked wrappers use the registry automatically. They will emit
`identity_result=TARGET_IDENTITY_OK` before access, and Stick upload repeats
the check after PlatformIO completes:

```sh
tools/flash-stick.sh <candidate-port>
tools/verify-u184.sh <candidate-port>
tools/deploy-u184.sh <candidate-port>
```

Do not call a raw PlatformIO upload, a U184 bridge command, or a serial tool
with an unverified port to work around this gate.

## Required preflight record

Before every hardware command, print and independently check:

```text
requested_role=<stick_s3_u184|cardputer_adv>
resolved_port=/dev/cu/...
probed_mac=<12 lowercase hex>
registered_role=<role matching that mac>
usb_location=<current topology path>
image_or_operation=<exact PlatformIO environment or read-only command>
identity_result=TARGET_IDENTITY_OK
```

Only a complete exact match permits action. Close probe handle before opening
the next serial client. One process owns one port at a time.

## Role routing

| Requested work | Required enrolled role | Allowed project/tooling |
| --- | --- | --- |
| Stick portrait host build/flash | `stick_s3_u184` | This repository, `m5stack-sticks3` only |
| U184 verify, bridge, power control, or U184 DFU | `stick_s3_u184` | This repository after Stick preflight |
| Cardputer firmware, Launcher, OTA, or recovery | `cardputer_adv` | Cardputer repository only |

Never pass Cardputer port to `tools/flash-stick.sh`, `tools/verify-u184.sh`,
or `tools/deploy-u184.sh`. Never pass a Stick port to Cardputer tools.

## Abort policy

Abort before device access when a role is missing, MAC mismatches, a second
candidate has same apparent firmware, topology differs from enrollment, port
is busy, or physical/operator confirmation conflicts. There is no force,
guessed-port, fallback-port, or automatic re-enrollment path.

After a completed operation, repeat the MAC probe and report it. This proves
which hardware changed; a successful uploader alone does not.
