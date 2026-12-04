#!/usr/bin/env python3
"""Verify Switch NRO icon asset, Makefile NACP metadata, and NRO ASET section."""
from __future__ import annotations

import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ICON_PATH = ROOT / "switch" / "assets" / "icon.jpg"
MAKEFILE_PATH = ROOT / "switch" / "Makefile"
NRO_CANDIDATES = (
    ROOT / "build" / "switch" / "m3" / "sims2_m3.nro",
    ROOT / "build" / "switch" / "sims2.nro",
)


def parse_jpeg_dimensions(data: bytes) -> tuple[int, int, int]:
    """Return (width, height, sof_marker) for a JPEG or raise ValueError."""
    if not data.startswith(b"\xff\xd8"):
        raise ValueError("not a JPEG (missing SOI)")
    pos = 2
    while pos + 4 <= len(data):
        if data[pos] != 0xFF:
            raise ValueError(f"invalid JPEG marker at {pos}")
        marker = data[pos + 1]
        pos += 2
        if marker in (0xD8, 0xD9, 0x01) or (0xD0 <= marker <= 0xD7):
            continue
        if pos + 2 > len(data):
            break
        seg_len = struct.unpack(">H", data[pos : pos + 2])[0]
        if marker in (0xC0, 0xC1, 0xC2):
            height, width = struct.unpack(">HH", data[pos + 3 : pos + 7])
            return width, height, marker
        pos += seg_len
    raise ValueError("no SOF frame found in JPEG")


def parse_makefile_vars(path: Path) -> dict[str, str]:
    """Extract simple ?= or := assignments from switch/Makefile."""
    vars_found: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        m = re.match(r"^(APP_(?:TITLE|AUTHOR|VERSION|ICON))\s*[?:]?=\s*(.+?)\s*$", line)
        if m:
            vars_found[m.group(1)] = m.group(2).strip().strip('"').strip("'")
    return vars_found


def parse_nro_aset(nro_bytes: bytes) -> tuple[bytes, bytes]:
    """Parse ASET section from NRO bytes and return (icon_bytes, nacp_bytes)."""
    if len(nro_bytes) < 0x20 or nro_bytes[0x10:0x14] != b"NRO0":
        raise ValueError("not a valid NRO0 binary")
    nro_size = struct.unpack_from("<I", nro_bytes, 0x18)[0]
    if len(nro_bytes) < nro_size + 0x38:
        raise ValueError("no ASET section after NRO body")
    aset = nro_bytes[nro_size:]
    if aset[:4] != b"ASET":
        raise ValueError(f"expected ASET magic at {nro_size:#x}, got {aset[:4]!r}")
    icon_off, icon_sz = struct.unpack_from("<QQ", aset, 0x08)
    nacp_off, nacp_sz = struct.unpack_from("<QQ", aset, 0x18)
    return aset[icon_off : icon_off + icon_sz], aset[nacp_off : nacp_off + nacp_sz]


def main() -> int:
    if not ICON_PATH.is_file():
        print(f"FAIL: missing {ICON_PATH.relative_to(ROOT)}", file=sys.stderr)
        return 1
    width, height, sof = parse_jpeg_dimensions(ICON_PATH.read_bytes())
    if (width, height) != (256, 256) or sof != 0xC0:
        print(f"FAIL: icon must be 256x256 baseline JPEG (got {width}x{height}, SOF={sof:#x})", file=sys.stderr)
        return 1

    mf_vars = parse_makefile_vars(MAKEFILE_PATH)
    for key in ("APP_TITLE", "APP_AUTHOR", "APP_VERSION", "APP_ICON"):
        if not mf_vars.get(key):
            print(f"FAIL: {key} not defined in switch/Makefile", file=sys.stderr)
            return 1

    checked_nro = False
    for nro_path in NRO_CANDIDATES:
        if nro_path.is_file():
            checked_nro = True
            icon_bytes, nacp_bytes = parse_nro_aset(nro_path.read_bytes())
            w, h, _ = parse_jpeg_dimensions(icon_bytes)
            if (w, h) != (256, 256):
                print(f"FAIL: embedded NRO icon is {w}x{h}", file=sys.stderr)
                return 1
            title = mf_vars["APP_TITLE"].encode("utf-8")
            author = mf_vars["APP_AUTHOR"].encode("utf-8")
            if title not in nacp_bytes or author not in nacp_bytes:
                print(f"FAIL: NACP in {nro_path.name} missing title/author", file=sys.stderr)
                return 1

    suffix = " (including NRO ASET)" if checked_nro else " (host assets/Makefile only; no NRO built)"
    print(f"PASS: check_switch_nro_icon{suffix}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
