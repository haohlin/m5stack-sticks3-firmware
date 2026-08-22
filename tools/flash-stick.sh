#!/bin/sh
# Direct USB upload for M5StickS3 only. U184 is never flashed by this script.
set -eu

if [ "$#" -ne 1 ]; then
    printf '%s\n' "Usage: $0 /dev/cu.usbmodemXXXX" >&2
    exit 2
fi

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
identity_gate="$project_root/tools/verify-device-identity.py"
pio_bin=${PIO:-"$HOME/.platformio/penv/bin/pio"}

if [ ! -x "$identity_gate" ]; then
    printf '%s\n' 'Device identity gate is missing; refusing to upload.' >&2
    exit 1
fi

# A transient /dev/cu name never authorizes a flash. This checks its current
# USB identity against the human-confirmed private registry before PlatformIO
# is allowed to open it.
"$identity_gate" --role stick_s3_u184 --port "$1" --operation 'M5StickS3 firmware upload'

if [ ! -x "$pio_bin" ]; then
    pio_bin=$(command -v pio || true)
fi
if [ -z "$pio_bin" ] || [ ! -x "$pio_bin" ]; then
    printf '%s\n' 'PlatformIO is missing; install PlatformIO Core or set PIO=/absolute/path/to/pio.' >&2
    exit 1
fi

"$pio_bin" run --project-dir "$project_root/meshtastic" -e m5stack-sticks3 -t upload --upload-port "$1"

# Detect an unplug/replug or cable swap that happened while PlatformIO ran.
"$identity_gate" --role stick_s3_u184 --port "$1" --operation 'post-upload M5StickS3 identity check'
