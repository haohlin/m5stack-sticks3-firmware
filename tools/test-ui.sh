#!/bin/sh
# Fast host-only checks for pure UI/profile helpers.
set -eu

project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
test_binary=$(mktemp "${TMPDIR:-/tmp}/sticks3-ui-test.XXXXXX")
trap 'rm -f "$test_binary"' EXIT HUP INT TERM

c++ -std=c++11 -Wall -Wextra -Werror \
    -I"$project_root/meshtastic/src" \
    "$project_root/meshtastic/test/ui_model_test.cpp" \
    -o "$test_binary"
"$test_binary"
printf '%s\n' 'STICKS3_UI_TEST_OK'
