"""E9 static check: the rename path must not fsync a directory on Switch.

libnx's fsdev_open only opens files (fsFsOpenFile), so open(dir, O_DIRECTORY) fails with ENOENT on Switch. The failure
made sync_ok false for every rename and logged "rename destination directory fsync failed" (emulator job 104738-78ca9d).
"""
import re
import sys
from pathlib import Path

FILES = Path(__file__).resolve().parent.parent / "android" / "host" / "files.c"


def main() -> int:
    text = FILES.read_text(encoding="utf-8")
    body = re.search(r"static int sync_move_directory\(.*?\n}\n", text, re.S)
    assert body, "sync_move_directory not found"
    assert re.search(r"#define VOID_DIRECTORY_FSYNC \(!VOID_PLATFORM_IS_SWITCH\)", text), "missing VOID_DIRECTORY_FSYNC policy"
    guard = re.search(r"if \(!VOID_DIRECTORY_FSYNC\) return 0;", body.group(0))
    assert guard, "sync_move_directory must return 0 when the platform cannot open directories"
    assert body.group(0).index("if (!VOID_DIRECTORY_FSYNC)") < body.group(0).index("open("), "the guard must come before open()"
    print("OK: directory fsync skipped on Switch")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as error:
        print("FAIL: %s" % error)
        sys.exit(1)
