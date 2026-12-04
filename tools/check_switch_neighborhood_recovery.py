#!/usr/bin/env python3
"""Host check for switch/app neighborhood_recovery (port of NeighborhoodRecovery.java)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import switch_host_check as host  # noqa: E402

SOURCES = ["neighborhood_recovery.c", "neighborhood_move.c", "neighborhood_resolve.c", "neighborhood_names.c", "file_system.c"]
HEADERS = ["neighborhood_recovery.h", "neighborhood_internal.h", "file_system.h"]
FORBIDDEN = ("#include <switch", "libnx.h", "jni.h", "#include <android", "clock(", "getenv(", "time(", "rand(",
             "remove(", "rename(", "fopen(")
MAX_MODULE_LINES = 200


def main():
    paths = [host.APP / name for name in SOURCES + HEADERS]
    host.require_files(paths + [host.TESTS / "fake_file_system.h"])
    host.require_header_words(host.APP / "neighborhood_recovery.h",
                              ("Purpose", "DEVIATIONS", "Failure", "NeighborhoodRecovery.java"))
    host.forbid_text(paths, FORBIDDEN)
    for path in paths:
        if len(path.read_text().splitlines()) > MAX_MODULE_LINES:
            sys.exit("%s is over %d lines" % (path.name, MAX_MODULE_LINES))
    host.run_probe("neighborhood_recovery", "neighborhood_recovery_check.c", SOURCES)


if __name__ == "__main__":
    main()
