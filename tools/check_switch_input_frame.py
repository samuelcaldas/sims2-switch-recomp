#!/usr/bin/env python3
"""Host check for switch/app/input_frame (header documentation words and C probe)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

HEADER = host.APP / "input_frame.h"
DOC_WORDS = ("Purpose", "Coordinates", "Failure", "Limits", "timestamp_ms")
FORBIDDEN = ("libnx.h", "switch.h", "jni.h", "android/")


def main():
    host.require_files([HEADER])
    host.require_header_words(HEADER, DOC_WORDS)
    host.forbid_text([HEADER, host.APP / "input_frame.c"] if (host.APP / "input_frame.c").exists()
                     else [HEADER], FORBIDDEN)
    host.run_probe("input_frame", "input_frame_check.c", ["input_frame.c"])


if __name__ == "__main__":
    main()
