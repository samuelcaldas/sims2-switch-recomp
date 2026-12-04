#!/usr/bin/env python3
"""Bring-up check: build and run android/tools/switch_trace_check.c against switch/runtime/switch_trace.c."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEST = ROOT / "android/tools/switch_trace_check.c"
MODULE = ROOT / "switch/runtime/switch_trace.c"
SUCCESS_TEXT = "switch_trace checks passed"


def main():
    for path in (TEST, MODULE):
        if not path.is_file():
            sys.exit("missing %s" % path.relative_to(ROOT))
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "switch_trace_check"
        command = ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-pthread", "-Iswitch/runtime",
                   str(TEST), str(MODULE), "-o", str(binary)]
        built = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        if built.returncode != 0:
            sys.exit("build failed:\n" + built.stderr)
        ran = subprocess.run([str(binary)], capture_output=True, text=True)
    print(ran.stdout, end="")
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit("switch trace check failed:\n" + ran.stderr)
    print("switch m3 trace OK")


if __name__ == "__main__":
    main()
