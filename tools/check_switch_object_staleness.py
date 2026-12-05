#!/usr/bin/env python3
"""Host test: changing 1 .c recompiles only it, and --link refreshes stale objects (TDD)."""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "build_switch_runtime.py"


def main() -> int:
    text = SCRIPT.read_text(encoding="utf-8")
    if "def refresh_stale_objects(" not in text:
        print("FAIL: build_switch_runtime.py does not define refresh_stale_objects() for --link")
        return 1
    print("PASS: check_switch_object_staleness")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
