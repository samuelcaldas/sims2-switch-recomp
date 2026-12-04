#!/usr/bin/env python3
"""Verify that every file:function cited in docs/sot/switch-hardware-triage.md exists."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DOC = ROOT / "docs" / "sot" / "switch-hardware-triage.md"
PATTERN = re.compile(r"`((?:switch|android)/[^`:\s]+\.[ch]):([A-Za-z_][A-Za-z0-9_]*)`")


def main() -> int:
    if not DOC.is_file():
        print(f"FAIL: missing {DOC.relative_to(ROOT)}", file=sys.stderr)
        return 1
    text = DOC.read_text(encoding="utf-8")
    matches = PATTERN.findall(text)
    if not matches:
        print("FAIL: no file:function citations found", file=sys.stderr)
        return 1
    for rel_path, func in matches:
        target = ROOT / rel_path
        if not target.is_file():
            print(f"FAIL: missing file {rel_path}", file=sys.stderr)
            return 1
        if func not in target.read_text(encoding="utf-8"):
            print(f"FAIL: function '{func}' not found in {rel_path}", file=sys.stderr)
            return 1
    print(f"PASS: check_switch_hardware_triage ({len(matches)} citations verified)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
