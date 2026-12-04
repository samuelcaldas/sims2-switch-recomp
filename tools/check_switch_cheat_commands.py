#!/usr/bin/env python3
"""Host check for switch/app/cheat_commands and text_input (port of CheatCommands.java)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

PURE_SOURCES = ["cheat_commands.c", "cheat_groups.c", "cheat_input.c", "text_input.c", "text_input_scripted.c"]
HEADERS = ["cheat_commands.h", "text_input.h", "text_input_scripted.h", "text_input_swkbd.h"]
ADAPTER = "text_input_swkbd.c"
FORBIDDEN = ("#include <switch", "libnx.h", "jni.h", "#include <android", "clock(")
MAX_MODULE_LINES = 200


def main():
    names = PURE_SOURCES + HEADERS + [ADAPTER]
    host.require_files([host.APP / name for name in names])
    host.require_header_words(host.APP / "cheat_commands.h", ("Purpose", "Limits", "Failure", "CheatCommands.java"))
    host.require_header_words(host.APP / "text_input.h", ("Purpose", "Contract", "Failure"))
    host.require_header_words(host.APP / "text_input_swkbd.h", ("COMPILE-CHECKED ONLY", "UNVERIFIED"))
    pure = [host.APP / name for name in PURE_SOURCES + HEADERS[:3]]
    host.forbid_text(pure, FORBIDDEN)  # only the swkbd adapter may include libnx
    for name in names:
        if len((host.APP / name).read_text().splitlines()) > MAX_MODULE_LINES:
            sys.exit("%s is over %d lines" % (name, MAX_MODULE_LINES))
    host.run_probe("cheat_commands", "cheat_commands_check.c", PURE_SOURCES)


if __name__ == "__main__":
    main()
