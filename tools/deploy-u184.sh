#!/bin/sh
# Build U184 firmware and deploy it through connected M5StickS3 flash bridge.
set -eu

if [ "$#" -ne 1 ]; then
    printf '%s\n' "Usage: $0 /dev/cu.usbmodemXXXX" >&2
    exit 2
fi

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
firmware_root="$project_root/meshtastic-firmware"
identity_gate="$project_root/tools/verify-device-identity.py"

if [ ! -x "$identity_gate" ]; then
    printf '%s\n' 'Device identity gate is missing; refusing to build or deploy through the StickS3 bridge.' >&2
    exit 1
fi

"$identity_gate" --role stick_s3_u184 --port "$1" --operation 'U184 deployment through StickS3'

if [ ! -x "$firmware_root/tools/u184-build-deploy.py" ]; then
    printf '%s\n' 'Meshtastic firmware submodule missing. Run: git submodule update --init --recursive' >&2
    exit 1
fi

exec python3 "$firmware_root/tools/u184-build-deploy.py" \
    --deploy --stick-host-ui --port "$1"
