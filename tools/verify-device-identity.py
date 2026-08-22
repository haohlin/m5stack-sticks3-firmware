#!/usr/bin/env python3
"""Fail-closed physical-device identity check for StickS3 operations.

The macOS default backend reads the I/O Registry only.  It does not open the
serial device, reset an ESP32-S3, or write to either connected device.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import plistlib
import re
import subprocess
import sys
from dataclasses import dataclass
from typing import Any, Iterable


ROLES = ("stick_s3_u184", "cardputer_adv")
MAC_PATTERN = re.compile(r"(?:MAC:\s*)?([0-9A-Fa-f]{2}(?::|-)?[0-9A-Fa-f]{2}(?::|-)?[0-9A-Fa-f]{2}(?::|-)?[0-9A-Fa-f]{2}(?::|-)?[0-9A-Fa-f]{2}(?::|-)?[0-9A-Fa-f]{2})")


class IdentityError(Exception):
    """A controlled identity-gate failure with a stable operator marker."""

    def __init__(self, marker: str, message: str) -> None:
        self.marker = marker
        super().__init__(message)


@dataclass(frozen=True)
class ProbeResult:
    mac: str
    usb_location: str | None
    source: str


@dataclass(frozen=True)
class ResolvedRolePort:
    port: str
    probe: ProbeResult


def normalized_mac(value: object) -> str | None:
    """Return twelve lowercase hex characters, or None for a non-MAC value."""
    if not isinstance(value, str):
        return None
    candidate = re.sub(r"[^0-9A-Fa-f]", "", value)
    if len(candidate) != 12 or not re.fullmatch(r"[0-9A-Fa-f]{12}", candidate):
        return None
    return candidate.lower()


def format_location(value: object) -> str | None:
    if isinstance(value, int):
        return f"0x{value:08x}"
    if isinstance(value, str) and value:
        return value
    return None


def node_value(node: dict[str, Any], *keys: str) -> object | None:
    for container in (node, node.get("IORegistryEntryProperties", {})):
        if isinstance(container, dict):
            for key in keys:
                if key in container:
                    return container[key]
    return None


def node_children(node: dict[str, Any]) -> Iterable[dict[str, Any]]:
    children = node.get("IORegistryEntryChildren", [])
    if isinstance(children, list):
        yield from (child for child in children if isinstance(child, dict))


def probe_macos_ioreg(port: str) -> ProbeResult:
    """Map a serial callout device to its USB device serial number read-only."""
    if sys.platform != "darwin":
        raise IdentityError(
            "IDENTITY_PLATFORM_UNSUPPORTED",
            "The no-serial identity backend currently requires macOS I/O Registry.",
        )
    try:
        completed = subprocess.run(
            ["ioreg", "-a", "-p", "IOService", "-l", "-w", "0"],
            check=True,
            capture_output=True,
            timeout=10,
        )
        roots = plistlib.loads(completed.stdout)
    except (FileNotFoundError, subprocess.CalledProcessError, subprocess.TimeoutExpired, plistlib.InvalidFileException) as error:
        raise IdentityError("IDENTITY_PROBE_UNAVAILABLE", f"Cannot read macOS USB metadata: {error}") from error

    candidates: list[ProbeResult] = []

    def walk(node: dict[str, Any], inherited_mac: str | None, inherited_location: str | None) -> None:
        mac = normalized_mac(node_value(node, "USB Serial Number", "kUSBSerialNumberString")) or inherited_mac
        location = format_location(node_value(node, "locationID", "kUSBDevicePropertyLocationID")) or inherited_location
        callout = node_value(node, "IOCalloutDevice")
        if callout == port:
            if mac is None:
                raise IdentityError(
                    "IDENTITY_PORT_NOT_MAPPED",
                    f"{port} has no USB device serial number in the I/O Registry.",
                )
            candidates.append(ProbeResult(mac=mac, usb_location=location, source="macos-ioreg"))
        for child in node_children(node):
            walk(child, mac, location)

    root_nodes = roots if isinstance(roots, list) else [roots]
    for root in root_nodes:
        if isinstance(root, dict):
            walk(root, None, None)
    if len(candidates) != 1:
        raise IdentityError(
            "IDENTITY_PORT_NOT_MAPPED",
            f"Expected exactly one USB mapping for {port}; found {len(candidates)}.",
        )
    return candidates[0]


def probe_external_command(port: str, probe: str) -> ProbeResult:
    """Test hook for a non-writing probe; production uses the I/O Registry."""
    try:
        completed = subprocess.run(
            [probe, "--port", port, "chip_id"],
            check=True,
            text=True,
            capture_output=True,
            timeout=10,
        )
    except (FileNotFoundError, subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
        raise IdentityError("IDENTITY_PROBE_UNAVAILABLE", f"Identity probe failed: {error}") from error
    match = MAC_PATTERN.search(completed.stdout + "\n" + completed.stderr)
    if match is None:
        raise IdentityError("IDENTITY_MAC_UNAVAILABLE", "Identity probe did not report an ESP32-S3 MAC.")
    mac = normalized_mac(match.group(1))
    if mac is None:
        raise IdentityError("IDENTITY_MAC_UNAVAILABLE", "Identity probe returned an invalid MAC.")
    return ProbeResult(mac=mac, usb_location=None, source="external-test-probe")


def require_unowned_port(port: str) -> None:
    """Prevent a browser or monitor from racing the later device operation."""
    try:
        completed = subprocess.run(
            ["lsof", "-n", "-Fpc", "--", port],
            text=True,
            capture_output=True,
            timeout=5,
        )
    except (FileNotFoundError, subprocess.TimeoutExpired) as error:
        raise IdentityError("IDENTITY_PORT_OWNERSHIP_UNKNOWN", f"Cannot check ownership of {port}: {error}") from error
    if completed.returncode not in (0, 1):
        raise IdentityError("IDENTITY_PORT_OWNERSHIP_UNKNOWN", f"Cannot check ownership of {port}.")
    if completed.stdout.strip():
        raise IdentityError("IDENTITY_PORT_BUSY", f"{port} is already open; close its browser, monitor, or uploader first.")


def serial_callout_ports() -> list[str]:
    prefixes = ("cu.usbmodem", "cu.usbserial", "cu.wchusbserial", "cu.SLAB_USBtoUART")
    try:
        return sorted(str(entry) for entry in pathlib.Path("/dev").iterdir() if entry.name.startswith(prefixes))
    except OSError as error:
        raise IdentityError("IDENTITY_PROBE_UNAVAILABLE", f"Cannot list macOS serial callouts: {error}") from error


def load_registry(path: pathlib.Path, required_role: str) -> dict[str, dict[str, str]]:
    if not path.is_file():
        raise IdentityError(
            "IDENTITY_REGISTRY_MISSING",
            f"No private device registry at {path}. Do not guess a port or auto-enroll a device.",
        )
    try:
        raw = json.loads(path.read_text())
        roles = raw["roles"]
    except (OSError, ValueError, KeyError, TypeError) as error:
        raise IdentityError("IDENTITY_REGISTRY_INVALID", f"Cannot read private device registry: {error}") from error
    if not isinstance(roles, dict):
        raise IdentityError("IDENTITY_REGISTRY_INVALID", "Registry roles must be an object.")

    validated: dict[str, dict[str, str]] = {}
    used_macs: set[str] = set()
    for role, entry in roles.items():
        if role not in ROLES:
            raise IdentityError("IDENTITY_REGISTRY_INVALID", f"Registry has unknown role {role}.")
        if not isinstance(entry, dict):
            raise IdentityError("IDENTITY_REGISTRY_INVALID", f"Registry entry for {role} is not an object.")
        mac = normalized_mac(entry.get("esp32s3_mac"))
        location = entry.get("usb_location")
        confirmed_at = entry.get("confirmed_at")
        if mac is None or not isinstance(location, str) or not location or not isinstance(confirmed_at, str) or not confirmed_at:
            raise IdentityError("IDENTITY_REGISTRY_INVALID", f"Registry entry for {role} is incomplete.")
        if mac in used_macs:
            raise IdentityError("IDENTITY_REGISTRY_INVALID", "The two physical roles cannot share an ESP32-S3 MAC.")
        used_macs.add(mac)
        validated[role] = {"esp32s3_mac": mac, "usb_location": location, "confirmed_at": confirmed_at}
    if required_role not in validated:
        raise IdentityError("IDENTITY_REGISTRY_INVALID", f"Registry lacks {required_role}.")
    return validated


def resolve_role_port(
    role: str,
    registry: dict[str, dict[str, str]],
    candidates: Iterable[str],
    probe: Any = probe_macos_ioreg,
) -> ResolvedRolePort | None:
    """Find one attached, already-enrolled role without opening a serial port."""
    expected = registry[role]
    matches: list[ResolvedRolePort] = []
    for port in candidates:
        try:
            observed = probe(port)
        except IdentityError as error:
            if error.marker == "IDENTITY_PORT_NOT_MAPPED":
                continue
            raise
        if observed.mac != expected["esp32s3_mac"]:
            continue
        if observed.usb_location is not None and observed.usb_location != expected["usb_location"]:
            continue
        matches.append(ResolvedRolePort(port=port, probe=observed))
    if len(matches) > 1:
        raise IdentityError("IDENTITY_ROLE_AMBIGUOUS", f"More than one serial callout matches {role}.")
    return matches[0] if matches else None


def print_probe(result: ProbeResult) -> None:
    print(f"observed_mac={result.mac}")
    print(f"observed_usb_location={result.usb_location or 'unavailable'}")
    print(f"identity_probe={result.source}")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    selection = parser.add_mutually_exclusive_group(required=True)
    selection.add_argument("--role", choices=ROLES, help="Physical device role required for the operation.")
    selection.add_argument("--inspect-port", action="store_true", help="Read USB identity only; never enrolls or authorizes an action.")
    selection.add_argument("--resolve-role", choices=ROLES, help="Find an enrolled role's current USB serial callout without opening it.")
    parser.add_argument("--port", help="Current macOS serial callout path.")
    parser.add_argument("--operation", default="identity inspection", help="Label recorded with a successful authorization.")
    parser.add_argument(
        "--registry",
        type=pathlib.Path,
        default=pathlib.Path.home() / ".config" / "m5stack-sticks3-firmware" / "device-identities.json",
        help="Private local registry; it is never created or changed by this command.",
    )
    parser.add_argument("--probe", help=argparse.SUPPRESS)
    arguments = parser.parse_args()
    if not arguments.resolve_role and not arguments.port:
        parser.error("--port is required with --role or --inspect-port")
    return arguments


def main() -> int:
    arguments = parse_args()
    try:
        if arguments.resolve_role:
            try:
                registry = load_registry(arguments.registry, arguments.resolve_role)
            except IdentityError as error:
                if error.marker == "IDENTITY_REGISTRY_INVALID" and str(error) == f"Registry lacks {arguments.resolve_role}.":
                    print(f"requested_role={arguments.resolve_role}")
                    print("identity_result=TARGET_NOT_ENROLLED")
                    return 0
                raise
            resolved = resolve_role_port(arguments.resolve_role, registry, serial_callout_ports())
            if resolved is None:
                print(f"requested_role={arguments.resolve_role}")
                print("identity_result=TARGET_NOT_ATTACHED")
                return 0
            print(f"requested_role={arguments.resolve_role}")
            print(f"resolved_port={resolved.port}")
            print(f"registered_role={arguments.resolve_role}")
            print_probe(resolved.probe)
            print(f"usb_location={resolved.probe.usb_location or 'unavailable'}")
            print("identity_result=TARGET_IDENTITY_OK")
            return 0

        assert arguments.port is not None
        registry = None if arguments.inspect_port else load_registry(arguments.registry, arguments.role)
        if not arguments.probe:
            require_unowned_port(arguments.port)
        result = probe_external_command(arguments.port, arguments.probe) if arguments.probe else probe_macos_ioreg(arguments.port)
        if arguments.inspect_port:
            print_probe(result)
            print("identity_result=UNENROLLED_INSPECTION_ONLY")
            return 0

        assert registry is not None
        assert arguments.role is not None
        registered_role = next((role for role, entry in registry.items() if entry["esp32s3_mac"] == result.mac), None)
        if registered_role is None:
            raise IdentityError("IDENTITY_UNREGISTERED_DEVICE", "Observed ESP32-S3 is not in the private registry.")
        if registered_role != arguments.role:
            raise IdentityError(
                "IDENTITY_MISMATCH",
                f"Requested {arguments.role}, but this port belongs to {registered_role}. Operation blocked.",
            )
        expected_location = registry[arguments.role]["usb_location"]
        if result.usb_location is not None and expected_location != result.usb_location:
            raise IdentityError(
                "IDENTITY_LOCATION_MISMATCH",
                f"{arguments.role} is at {result.usb_location}, not its confirmed USB location. Operation blocked.",
            )
        print(f"requested_role={arguments.role}")
        print(f"resolved_port={arguments.port}")
        print(f"registered_role={registered_role}")
        print(f"image_or_operation={arguments.operation}")
        print_probe(result)
        print(f"usb_location={result.usb_location or 'unavailable'}")
        print("identity_result=TARGET_IDENTITY_OK")
        return 0
    except IdentityError as error:
        print(f"{error.marker}: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
