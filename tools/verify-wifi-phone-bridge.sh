#!/bin/sh
# Identity-gated activation check for the StickS3 Wi-Fi PhoneAPI bridge.
set -eu

if [ "$#" -ne 1 ]; then
    printf '%s\n' "Usage: $0 /dev/cu.usbmodemXXXX" >&2
    exit 2
fi

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
firmware_root="$project_root/meshtastic-firmware"
recovery_python="$firmware_root/.local/u184-recovery-venv/bin/python"
identity_gate="$project_root/tools/verify-device-identity.py"

if [ ! -x "$identity_gate" ]; then
    printf '%s\n' 'Device identity gate is missing; refusing to activate the Wi-Fi bridge.' >&2
    exit 1
fi
if [ ! -x "$recovery_python" ]; then
    printf '%s\n' 'U184 recovery tools are missing; run tools/verify-u184.sh first.' >&2
    exit 1
fi

"$identity_gate" --role stick_s3_u184 --port "$1" --operation 'Wi-Fi PhoneAPI bridge activation check'
exec "$recovery_python" "$project_root/tools/verify-wifi-phone-bridge.py" --port "$1" --firmware-root "$firmware_root"
