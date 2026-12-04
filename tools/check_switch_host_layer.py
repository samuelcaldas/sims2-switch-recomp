#!/usr/bin/env python3
"""Host checks for switch/host: services (SHA-256, UUID, clock, POSIX files), HID mapping, view fit
and the input bridge. Pure C probes compiled with the system compiler; no libnx."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

FORBIDDEN_IN_PURE = ("libnx.h", "switch.h", "jni.h", "android/")
PURE_SOURCES = ("sha256.c", "uuid_source.c", "file_system_posix.c", "recovery_environment.c",
                "platform_posix.c", "hid_snapshot.c", "view_fit.c", "input_bridge.c")
TOUCH_SOURCES = ["touch_back.c", "touch_capture.c", "touch_chord.c", "touch_clear.c", "touch_click.c",
                 "touch_down.c", "touch_pair.c", "touch_pointer.c", "touch_query.c", "touch_recognizer.c",
                 "touch_scroll.c", "touch_single.c", "touch_timers.c", "touch_up.c", "input_frame.c"]


def main():
    host.forbid_text([host.HOST / name for name in PURE_SOURCES if (host.HOST / name).exists()], FORBIDDEN_IN_PURE)
    host.run_probe("host_services", "host_services_check.c",
                   ["file_system.c", "neighborhood_recovery.c", "neighborhood_move.c", "neighborhood_names.c",
                    "neighborhood_resolve.c"],
                   ["sha256.c", "uuid_source.c", "file_system_posix.c", "recovery_environment.c",
                    "platform_posix.c"])
    host.run_probe("hid_snapshot", "hid_snapshot_check.c", ["input_frame.c"], ["hid_snapshot.c", "view_fit.c"])
    host.run_probe("input_bridge", "input_bridge_check.c", ["pad_mapper.c"] + TOUCH_SOURCES,
                   ["input_bridge.c", "view_fit.c"])


if __name__ == "__main__":
    main()
