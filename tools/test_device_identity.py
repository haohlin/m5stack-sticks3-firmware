#!/usr/bin/env python3
"""Regression tests for the no-guess USB target identity gate."""

from __future__ import annotations

import json
import pathlib
import subprocess
import sys
import tempfile
import unittest
import importlib.util


ROOT = pathlib.Path(__file__).resolve().parent.parent
GATE = ROOT / "tools" / "verify-device-identity.py"
GATE_SPEC = importlib.util.spec_from_file_location("verify_device_identity", GATE)
assert GATE_SPEC is not None and GATE_SPEC.loader is not None
GATE_MODULE = importlib.util.module_from_spec(GATE_SPEC)
sys.modules[GATE_SPEC.name] = GATE_MODULE
GATE_SPEC.loader.exec_module(GATE_MODULE)


class DeviceIdentityGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.work = pathlib.Path(self.temporary_directory.name)
        self.registry = self.work / "devices.json"
        self.probe = self.work / "esptool-probe"
        self.write_registry()

    def tearDown(self) -> None:
        self.temporary_directory.cleanup()

    def write_registry(self) -> None:
        self.registry.write_text(
            json.dumps(
                {
                    "version": 1,
                    "roles": {
                        "stick_s3_u184": {
                            "esp32s3_mac": "aabbccddeeff",
                            "usb_location": "USB-A",
                            "confirmed_at": "2026-08-22T00:00:00Z",
                        },
                        "cardputer_adv": {
                            "esp32s3_mac": "112233445566",
                            "usb_location": "USB-B",
                            "confirmed_at": "2026-08-22T00:00:00Z",
                        },
                    },
                }
            )
        )

    def run_gate(self, mac: str, role: str = "stick_s3_u184") -> subprocess.CompletedProcess[str]:
        self.probe.write_text(f"#!/bin/sh\nprintf '%s\\n' 'MAC: {mac}'\n")
        self.probe.chmod(0o755)
        return subprocess.run(
            [
                sys.executable,
                str(GATE),
                "--role",
                role,
                "--port",
                "/dev/null",
                "--operation",
                "m5stack-sticks3 upload",
                "--registry",
                str(self.registry),
                "--probe",
                str(self.probe),
            ],
            text=True,
            capture_output=True,
        )

    def test_accepts_only_the_enrolled_stick_mac(self) -> None:
        completed = self.run_gate("aa:bb:cc:dd:ee:ff")

        self.assertEqual(completed.returncode, 0, completed.stderr)
        self.assertIn("requested_role=stick_s3_u184", completed.stdout)
        self.assertIn("registered_role=stick_s3_u184", completed.stdout)
        self.assertIn("identity_result=TARGET_IDENTITY_OK", completed.stdout)

    def test_accepts_requested_role_when_other_role_is_not_enrolled(self) -> None:
        self.registry.write_text(
            json.dumps(
                {
                    "version": 1,
                    "roles": {
                        "stick_s3_u184": {
                            "esp32s3_mac": "aabbccddeeff",
                            "usb_location": "USB-A",
                            "confirmed_at": "2026-08-22T00:00:00Z",
                        }
                    },
                }
            )
        )

        completed = self.run_gate("aa:bb:cc:dd:ee:ff")

        self.assertEqual(completed.returncode, 0, completed.stderr)
        self.assertIn("identity_result=TARGET_IDENTITY_OK", completed.stdout)

    def test_rejects_cardputer_mac_for_a_stick_flash(self) -> None:
        completed = self.run_gate("11:22:33:44:55:66")

        self.assertNotEqual(completed.returncode, 0)
        self.assertIn("IDENTITY_MISMATCH", completed.stderr)

    def test_rejects_missing_enrollment(self) -> None:
        self.registry.unlink()
        completed = self.run_gate("aa:bb:cc:dd:ee:ff")

        self.assertNotEqual(completed.returncode, 0)
        self.assertIn("IDENTITY_REGISTRY_MISSING", completed.stderr)

    def test_resolves_the_requested_role_without_opening_other_device_ports(self) -> None:
        registry = GATE_MODULE.load_registry(self.registry, "stick_s3_u184")
        probes = {
            "/dev/cu.stick": GATE_MODULE.ProbeResult("aabbccddeeff", "USB-A", "test"),
            "/dev/cu.cardputer": GATE_MODULE.ProbeResult("112233445566", "USB-B", "test"),
        }

        result = GATE_MODULE.resolve_role_port(
            "stick_s3_u184", registry, probes.keys(), lambda port: probes[port]
        )

        self.assertEqual(result.port, "/dev/cu.stick")
        self.assertEqual(result.probe.mac, "aabbccddeeff")

    def test_role_discovery_reports_unenrolled_role_without_failing(self) -> None:
        self.registry.write_text(
            json.dumps(
                {
                    "version": 1,
                    "roles": {
                        "stick_s3_u184": {
                            "esp32s3_mac": "aabbccddeeff",
                            "usb_location": "USB-A",
                            "confirmed_at": "2026-08-22T00:00:00Z",
                        }
                    },
                }
            )
        )

        completed = subprocess.run(
            [sys.executable, str(GATE), "--resolve-role", "cardputer_adv", "--registry", str(self.registry)],
            text=True,
            capture_output=True,
        )

        self.assertEqual(completed.returncode, 0, completed.stderr)
        self.assertIn("identity_result=TARGET_NOT_ENROLLED", completed.stdout)


if __name__ == "__main__":
    unittest.main()
