#!/bin/sh
# Build U184 firmware and deploy it through connected M5StickS3 flash bridge.
set -eu

if [ "$#" -ne 1 ]; then
    printf '%s\n' "Usage: $0 /dev/cu.usbmodemXXXX" >&2
    exit 2
fi

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
firmware_root="$project_root/meshtastic-firmware"

if [ ! -x "$firmware_root/tools/u184-build-deploy.py" ]; then
    printf '%s\n' 'Meshtastic firmware submodule missing. Run: git submodule update --init --recursive' >&2
    exit 1
fi

exec python3 "$firmware_root/tools/u184-build-deploy.py" \
    --deploy --stick-host-ui --port "$1"
