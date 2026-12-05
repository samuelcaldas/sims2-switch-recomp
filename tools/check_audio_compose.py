#!/usr/bin/env python3
"""Verify emulator-audio service in docker/switch/emulator/compose.yml and its Dockerfile."""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COMPOSE = ROOT / "docker" / "switch" / "emulator" / "compose.yml"
DOCKERFILE = ROOT / "docker" / "switch-emulator-audio-test" / "Dockerfile"


def main() -> int:
    if not DOCKERFILE.is_file():
        print(f"FAIL: missing {DOCKERFILE.relative_to(ROOT)}", file=sys.stderr)
        return 1
    if not COMPOSE.is_file():
        print(f"FAIL: missing {COMPOSE.relative_to(ROOT)}", file=sys.stderr)
        return 1
    text = COMPOSE.read_text(encoding="utf-8")
    if "emulator-audio:" not in text:
        print("FAIL: emulator-audio service not found in compose.yml", file=sys.stderr)
        return 1
    print("PASS: check_audio_compose")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
