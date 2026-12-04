#!/usr/bin/env python3
"""Host check for switch/app/pad_mapper (port of GamepadLayer.java)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

HEADER = host.APP / "pad_mapper.h"
SOURCES = ["pad_mapper.c", "input_frame.c"]
FORBIDDEN = ("#include <switch", "libnx.h", "jni.h", "#include <android", "clock(")
MAX_MODULE_LINES = 200


def main():
    host.require_files([HEADER, *(host.APP / name for name in SOURCES)])
    host.require_header_words(HEADER, ("Purpose", "Docked", "Handheld", "gyro", "GamepadLayer.java"))
    host.forbid_text([host.APP / "pad_mapper.c", HEADER], FORBIDDEN)
    for name in ("pad_mapper.c", "pad_mapper.h"):
        if len((host.APP / name).read_text().splitlines()) > MAX_MODULE_LINES:
            sys.exit("%s is over %d lines" % (name, MAX_MODULE_LINES))
    host.run_probe("pad_mapper", "pad_mapper_check.c", SOURCES)


if __name__ == "__main__":
    main()
