#!/usr/bin/env python3
"""Host checks for switch/app preferences, display_settings, user_props_xml (GamePreferences.java port)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

PREFERENCE_SOURCES = ["preferences.c", "preferences_file.c", "file_system.c", "input_frame.c"]
DISPLAY_SOURCES = ["display_settings.c", "user_props_xml.c", "file_system.c"]
HEADERS = ["preferences.h", "preferences_table.h", "display_settings.h", "user_props_xml.h", "file_system.h"]
FORBIDDEN = ("#include <switch", "libnx.h", "jni.h", "#include <android", "clock(", "getenv(")
MAX_MODULE_LINES = 200


def main():
    names = sorted(set(PREFERENCE_SOURCES + DISPLAY_SOURCES + HEADERS))
    paths = [host.APP / name for name in names]
    host.require_files(paths + [host.TESTS / "fake_file_system.h"])
    host.require_header_words(host.APP / "preferences.h", ("Purpose", "Limits", "Failure", "GamePreferences.java"))
    host.require_header_words(host.APP / "display_settings.h", ("Purpose", "Limits", "Failure", "userProps.xml"))
    host.require_header_words(host.APP / "file_system.h", ("Purpose", "Contract"))
    host.forbid_text(paths, FORBIDDEN)
    for path in paths:
        if len(path.read_text().splitlines()) > MAX_MODULE_LINES:
            sys.exit("%s is over %d lines" % (path.name, MAX_MODULE_LINES))
    host.run_probe("preferences", "preferences_check.c", PREFERENCE_SOURCES)
    host.run_probe("display_settings", "display_settings_check.c", DISPLAY_SOURCES)


if __name__ == "__main__":
    main()
