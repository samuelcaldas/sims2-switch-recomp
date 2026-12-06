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
    text_body = body.group(0)
    switch_block = re.search(r"#if VOID_PLATFORM_IS_SWITCH\n.*?return 0;\n#endif\n", text_body, re.S)
    assert switch_block, "sync_move_directory must return 0 under #if VOID_PLATFORM_IS_SWITCH"
    assert text_body.index("#if VOID_PLATFORM_IS_SWITCH") < text_body.index("open("), "the guard must come before open()"
    print("OK: directory fsync skipped on Switch")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as error:
        print("FAIL: %s" % error)
        sys.exit(1)
