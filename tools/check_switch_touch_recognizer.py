#!/usr/bin/env python3
"""Host check for switch/app/touch_recognizer (port of TouchLayer.java): two C probes."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

SOURCES = ["touch_recognizer.c", "touch_query.c", "touch_back.c", "touch_clear.c", "touch_click.c",
           "touch_capture.c", "touch_controller.c", "touch_down.c", "touch_single.c",
           "touch_up.c", "touch_chord.c", "touch_pair.c", "touch_pointer.c", "touch_scroll.c",
           "touch_timers.c", "input_frame.c"]
PROBES = (("touch_recognizer", "touch_recognizer_check.c"),
          ("touch_recognizer_multi", "touch_recognizer_multi_check.c"))
HEADERS = ("touch_internal.h", "touch_recognizer.h", "touch_state.h", "touch_events.h", "touch_world.h",
           "touch_constants.h")
FORBIDDEN = ("#include <switch", "libnx.h", "jni.h", "android/", "clock(")
MAX_MODULE_LINES = 200


def check_sources():
    paths = [host.APP / name for name in SOURCES + list(HEADERS)]
    host.require_files(paths)
    host.require_header_words(host.APP / "touch_recognizer.h", ("Purpose", "Usage", "TouchLayer.java"))
    host.forbid_text([path for path in paths if path.suffix == ".c"], FORBIDDEN)
    long_files = [p.name for p in paths if len(p.read_text().splitlines()) > MAX_MODULE_LINES]
    if long_files:
        sys.exit("modules over %d lines: %s" % (MAX_MODULE_LINES, ", ".join(long_files)))


def main():
    check_sources()
    for name, probe in PROBES:
        host.run_probe(name, probe, SOURCES)


if __name__ == "__main__":
    main()
