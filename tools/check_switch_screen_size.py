#!/usr/bin/env python3
"""Static check: the Switch runtime reports its 1280x720 default window as the screen size.

Without it, android/host/main.c falls back to the weak void_android_screen_size (0x0) and
android/host/sims2_settings.c keeps its Android phone default of 2780x1264, so the console
renders 3.8x the pixels of its screen (console run hw-run-20261205-172437).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLATFORM = ROOT / "switch" / "runtime" / "switch_platform.c"
PATTERN = re.compile(
    r"void\s+void_android_screen_size\s*\(\s*int\s*\*\s*w\s*,\s*int\s*\*\s*h\s*\)\s*\{[^}]*"
    r"\*w\s*=\s*SWITCH_SCREEN_WIDTH[^}]*\*h\s*=\s*SWITCH_SCREEN_HEIGHT", re.S)


def main() -> int:
    source = PLATFORM.read_text(encoding="utf-8")
    failures = []
    if not PATTERN.search(source):
        failures.append("switch_platform.c does not define void_android_screen_size from SWITCH_SCREEN_*")
    if not re.search(r"#define\s+SWITCH_SCREEN_WIDTH\s+1280\b", source):
        failures.append("SWITCH_SCREEN_WIDTH is not 1280")
    if not re.search(r"#define\s+SWITCH_SCREEN_HEIGHT\s+720\b", source):
        failures.append("SWITCH_SCREEN_HEIGHT is not 720")
    for failure in failures:
        print(f"FAIL: {failure}")
    if failures:
        return 1
    print("switch screen size OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
