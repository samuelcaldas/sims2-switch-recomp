#!/usr/bin/env python3
"""Static check that probe_audio.c pre-queues ping-pong buffers without svcSleepThread."""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "switch" / "probe_audio" / "src" / "probe_audio.c"


def main() -> int:
    text = SRC.read_text(encoding="utf-8")
    if "svcSleepThread" in text:
        print("FAIL: probe_audio.c still calls svcSleepThread", file=sys.stderr)
        return 1
    if "audoutAppendAudioOutBuffer" not in text:
        print("FAIL: probe_audio.c does not pre-queue with audoutAppendAudioOutBuffer", file=sys.stderr)
        return 1
    print("PASS: check_probe_audio")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
