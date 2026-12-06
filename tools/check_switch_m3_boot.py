#!/usr/bin/env python3
"""Task 13 check: build and run android/tools/m3_boot_check.c against switch/m3/src/m3_boot.c and the
milestone module, and assert main.c carries the device-side markers and passes the 64 MiB stack."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEST = ROOT / "android/tools/m3_boot_check.c"
BOOT_DIR = ROOT / "switch/m3/src"
MAIN = BOOT_DIR / "main.c"
SOURCES = (BOOT_DIR / "m3_boot.c", ROOT / "switch/runtime/switch_milestone.c")
THREAD_CREATE = re.compile(r"threadCreate\s*\(([^;]*?)\)\s*;", re.S)


def require_files():
    for path in (TEST, MAIN, BOOT_DIR / "m3_boot.h", *SOURCES):
        if not path.is_file():
            sys.exit("missing %s" % path.relative_to(ROOT))


def build_and_run():
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "m3_boot_check"
        command = ["cc", "-std=gnu11", "-Wall", "-Wextra", "-O1", "-pthread", "-Iswitch/m3/src", "-Iswitch/runtime",
                   "-Iandroid/host", str(TEST), *map(str, SOURCES), "-o", str(binary)]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run([str(binary)], check=True)


def check_main_markers():
    text = MAIN.read_text()
    for needle in ("SIMS2_SWITCH_GAME_THREAD", "SIMS2_SWITCH_BACKING", "SIMS2_SWITCH_FS",
                   "guest_mem_switch_stats", "void_fs_handle_stats", "heartbeat_run"):
        if needle not in text:
            sys.exit("main.c lacks %s" % needle)
    # The console takes libnx's default NWindow (framebufferCreate) and its binder; the GLES renderer then
    # cannot configure its buffers (emulator iteration 5: STOP fatal ... description=7 in
    # switch_create_window_surface). The renderer owns the default window.
    if "consoleInit" in text or "consoleExit" in text:
        sys.exit("main.c must not take the default window with the console")


def thread_create_arguments(text):
    return [[part.strip() for part in call.split(",")] for call in THREAD_CREATE.findall(text)]


def check_thread_stacks():
    calls = [args for path in BOOT_DIR.glob("*.c") for args in thread_create_arguments(path.read_text())]
    if not calls:
        sys.exit("no threadCreate call in the boot path")
    for args in calls:
        if len(args) != 7 or args[3] != "NULL" or args[4] != "stack_bytes":
            sys.exit("threadCreate must take a NULL stack and stack_bytes: %s" % args)
    if "M3_GAME_STACK_BYTES" not in (BOOT_DIR / "m3_boot.c").read_text():
        sys.exit("m3_boot.c must pass M3_GAME_STACK_BYTES to start_game_thread")


def main():
    require_files()
    build_and_run()
    check_main_markers()
    check_thread_stacks()
    print("switch m3 boot OK")


if __name__ == "__main__":
    main()
