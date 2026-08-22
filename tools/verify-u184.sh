#!/bin/sh
# Read-only U184 configuration/API check. Add --power-cycle to prove persistence.
set -eu

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    printf '%s\n' "Usage: $0 /dev/cu.usbmodemXXXX [--power-cycle]" >&2
    exit 2
fi

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
firmware_root="$project_root/meshtastic-firmware"
recovery_python="$firmware_root/.local/u184-recovery-venv/bin/python"
identity_gate="$project_root/tools/verify-device-identity.py"

if [ ! -x "$identity_gate" ]; then
    printf '%s\n' 'Device identity gate is missing; refusing to access the StickS3 bridge.' >&2
    exit 1
fi

"$identity_gate" --role stick_s3_u184 --port "$1" --operation 'U184 runtime verification through StickS3'

if [ ! -x "$firmware_root/tools/bootstrap-u184-tools.sh" ]; then
    printf '%s\n' 'Meshtastic firmware submodule missing. Run: git submodule update --init --recursive' >&2
    exit 1
fi
if [ ! -x "$recovery_python" ]; then
    "$firmware_root/tools/bootstrap-u184-tools.sh"
fi

if [ "$#" -eq 2 ]; then
    exec "$recovery_python" "$firmware_root/tools/u184-runtime-verify.py" --port "$1" --power-cycle
fi
exec "$recovery_python" "$firmware_root/tools/u184-runtime-verify.py" --port "$1"
