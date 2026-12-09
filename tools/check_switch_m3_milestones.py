#!/usr/bin/env python3
"""Task 12 check: build and run android/tools/switch_milestone_check.c against switch/runtime/switch_milestone.c,
and assert the platform stubs define the symbols the host runtime needs on Switch."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEST = ROOT / "android/tools/switch_milestone_check.c"
MODULE = ROOT / "switch/runtime/switch_milestone.c"
DETAIL = ROOT / "switch/runtime/switch_exception_detail.c"
PLATFORM = ROOT / "switch/runtime/switch_platform.c"
EXCEPTION = ROOT / "switch/runtime/switch_exception.c"
PLATFORM_DEFINITIONS = ("void_android_game_exited", "s2r_vulkan_backend", "void_android_window_acquire",
                        "void_android_window_current", "void_android_window_ack", "void_android_frame_presented",
                        "void_android_renderer_failed", "switch_gles_report", "switch_gles_report_context",
                        "void_perf_hint_start", "void_perf_hint_report")


def require_file(path):
    if not path.is_file():
        sys.exit("missing %s" % path.relative_to(ROOT))


def build_and_run():
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "switch_milestone_check"
        command = ["cc", "-std=gnu11", "-Wall", "-Wextra", "-O1", "-pthread", "-Iswitch/runtime",
                   str(TEST), str(MODULE), str(DETAIL), "-o", str(binary)]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run([str(binary)], check=True)


def check_platform_definitions():
    text = PLATFORM.read_text()
    missing = [name for name in PLATFORM_DEFINITIONS if not re.search(r"^[^\n;]*\b%s\b[^;\n]*(\(|=)" % name, text, re.M)]
    if missing:
        sys.exit("switch_platform.c does not define %s" % missing)
    if 'switch_milestone_stop("guest-exit"' not in text:
        sys.exit("void_android_game_exited must stop with guest-exit")
    if 'switch_milestone_stop("renderer-failed"' not in text:
        sys.exit("void_android_renderer_failed must stop with renderer-failed")
    if "switch_milestone_first_present()" not in text:
        sys.exit("void_android_frame_presented must print the first-present milestone")
    if "nwindowGetDefault()" not in text:
        sys.exit("the window seam must hand the renderer the default nwindow")
    if "Vulkan is not built for Switch" not in text:
        sys.exit("the Vulkan backend must fail with its note")


def check_exception_stack(text):
    """libnx runs the handler on __nx_exception_stack, 0x400 bytes by default: less than the 1 KiB marker line
    buffer the handler fills, so the log call wrote into the memory below the stack."""
    size = re.search(r"#define EXCEPTION_STACK_BYTES\s+(\d+)u?\b", text)
    if not size or int(size.group(1)) < 16384:
        sys.exit("switch_exception.c: the handler stack must be at least 16 KiB (libnx's default is 0x400)")
    stack = re.search(r"^u8 __nx_exception_stack\[EXCEPTION_STACK_BYTES\]", text, re.M)
    sized = re.search(r"^u64 __nx_exception_stack_size = sizeof\(__nx_exception_stack\);", text, re.M)
    if not stack or not sized:
        sys.exit("switch_exception.c must define __nx_exception_stack and __nx_exception_stack_size (strong)")


def check_exception_hook():
    text = EXCEPTION.read_text()
    for needle in ("switch_install_exception_hook", "__libnx_exception_handler", '"exception"',
                   "switch_exception_detail(", "switch_milestone_exception(", "g_void_guest_base"):
        if needle not in text:
            sys.exit("switch_exception.c lacks %s" % needle)
    check_exception_stack(text)


def main():
    for path in (TEST, MODULE, DETAIL, PLATFORM, EXCEPTION, ROOT / "switch/runtime/switch_milestone.h"):
        require_file(path)
    build_and_run()
    check_platform_definitions()
    check_exception_hook()
    print("switch m3 milestones OK")


if __name__ == "__main__":
    main()
