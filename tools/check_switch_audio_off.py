#!/usr/bin/env python3
"""Static check: [debug] audio = false runs the game with the null sink only.

The launcher exports S2_AUDIO_OUTPUT=0 and switch/audio/runtime_audio.c then never opens audout; the null
sink consumes the FIFO at the output rate, so SND's audio clock keeps running silently, as in the Android
builds without a device (android/host/audio.c). Used to separate an audout stall from other stalls.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHECKS = (
    (ROOT / "switch/launcher/apply_settings_libnx.c", r'"S2_AUDIO_OUTPUT"\s*,\s*config->audio',
     "launcher does not export S2_AUDIO_OUTPUT from [debug] audio"),
    (ROOT / "switch/audio/runtime_audio.c", r'getenv\s*\(\s*"S2_AUDIO_OUTPUT"\s*\)',
     "runtime_audio.c does not read S2_AUDIO_OUTPUT"),
    (ROOT / "switch/audio/runtime_audio.c", r'report\s*\(\s*"null-forced"',
     "runtime_audio.c does not report the forced null sink"),
    (ROOT / "switch/audio/runtime_audio.c", r'audio_stall_expired\s*\(',
     "runtime_audio.c has no stalled-audout watchdog"),
    (ROOT / "switch/audio/runtime_audio.c", r'audio_progress_due\s*\(\s*device_frames\s*\)',
     "runtime_audio.c does not report audout progress"),
)


def main() -> int:
    failures = [message for path, pattern, message in CHECKS
                if not re.search(pattern, path.read_text(encoding="utf-8"))]
    for failure in failures:
        print(f"FAIL: {failure}")
    if failures:
        return 1
    print("switch audio off OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
