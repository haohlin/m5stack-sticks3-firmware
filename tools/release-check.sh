#!/bin/sh
# Local release gate. No CI by project choice.
set -eu

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
version=$(tr -d '\n' < "$project_root/VERSION")

case "$version" in
    [0-9]*.[0-9]*.[0-9]*) ;;
    *) printf '%s\n' "VERSION must be semantic X.Y.Z, got: $version" >&2; exit 1 ;;
esac

if [ -n "$(git -C "$project_root" status --porcelain)" ]; then
    printf '%s\n' 'Refusing release check with uncommitted changes.' >&2
    exit 1
fi

"$project_root/tools/test-ui.sh"
python3 "$project_root/meshtastic-firmware/tools/test_u184_runtime_verify.py"
"$project_root/tools/build-stick.sh"
printf 'STICKS3_RELEASE_CHECK_OK version=%s\n' "$version"
