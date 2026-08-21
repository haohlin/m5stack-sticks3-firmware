#!/bin/sh
# Build only. No device access or firmware write.
set -eu

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
pio_bin=${PIO:-"$HOME/.platformio/penv/bin/pio"}

if [ ! -x "$pio_bin" ]; then
    pio_bin=$(command -v pio || true)
fi
if [ -z "$pio_bin" ] || [ ! -x "$pio_bin" ]; then
    printf '%s\n' 'PlatformIO is missing; install PlatformIO Core or set PIO=/absolute/path/to/pio.' >&2
    exit 1
fi

exec "$pio_bin" run --project-dir "$project_root/meshtastic" -e m5stack-sticks3
