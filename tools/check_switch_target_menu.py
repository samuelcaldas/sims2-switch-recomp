#!/usr/bin/env python3
"""Host check for switch/app/target_menu (layout and hit-test model of WorldTargetMenu.java)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

HEADER = host.APP / "target_menu.h"
SOURCES = ["target_menu.c", "target_menu_input.c"]
FORBIDDEN = ("#include <switch", "libnx.h", "jni.h", "#include <android", "clock(", "draw", "gl")
MAX_MODULE_LINES = 200


def main():
    host.require_files([HEADER, *(host.APP / name for name in SOURCES)])
    host.require_header_words(HEADER, ("Purpose", "never draws", "Failure", "Limits", "WorldTargetMenu.java"))
    host.forbid_text([host.APP / name for name in SOURCES], FORBIDDEN[:5])
    for name in SOURCES + ["target_menu.h"]:
        if len((host.APP / name).read_text().splitlines()) > MAX_MODULE_LINES:
            sys.exit("%s is over %d lines" % (name, MAX_MODULE_LINES))
    host.run_probe("target_menu", "target_menu_check.c", SOURCES)


if __name__ == "__main__":
    main()
