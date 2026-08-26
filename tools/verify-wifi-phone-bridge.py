#!/usr/bin/env python3
"""Activate the StickS3 Wi-Fi PhoneAPI bridge through its checked USB command."""

from __future__ import annotations

import argparse
import importlib.util
import pathlib
import sys


def load_runtime_helper(firmware_root: pathlib.Path):
    path = firmware_root / "tools" / "u184-runtime-verify.py"
    spec = importlib.util.spec_from_file_location("u184_runtime_verify", path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load checked runtime helper: {path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--firmware-root", required=True)
    arguments = parser.parse_args()

    helper = load_runtime_helper(pathlib.Path(arguments.firmware_root))
    output = helper.collect_ui_command(arguments.port, b"wifi-bridge", 3.0)
    if b"[HOST] WIFI_BRIDGE_READY" not in output:
        tail = output[-320:].decode("utf-8", "replace")
        raise RuntimeError(f"Wi-Fi bridge did not start: {tail!r}")
    print("WIFI_BRIDGE_START_OK", flush=True)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError) as error:
        print(f"WIFI_BRIDGE_START_FAILED: {error}", file=sys.stderr)
        raise SystemExit(1)
