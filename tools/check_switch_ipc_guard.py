"""Host checks for the Switch IPC buffer guard (switch/runtime/switch_ipc_guard*.c).

The guard keeps guest-window (code memory, no IPC permission) addresses out of IPC buffers; see
docs/superpowers/specs/2026-12-06-fs-ipc-buffer-guard-design.md. Nothing here runs on Horizon.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent


def check_unit_test():
    """Build switch/tests/ipc_guard.c against the pure core and run it."""
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "ipc_guard"
        build = subprocess.run(
            ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread", "-Iswitch/runtime",
             "switch/tests/ipc_guard.c", "switch/runtime/switch_ipc_guard.c", "-o", str(binary)],
            cwd=REPO, capture_output=True, text=True)
        if build.returncode != 0:
            sys.exit("FAIL: ipc guard unit test does not build:\n" + build.stderr[-1500:])
        run = subprocess.run([str(binary)], capture_output=True, text=True)
        if run.returncode != 0:
            sys.exit("FAIL: ipc guard unit test failed (exit %d):\n%s" % (run.returncode, run.stderr[-1500:]))


def main():
    check_unit_test()
    print("switch ipc guard checks passed")


if __name__ == "__main__":
    main()
