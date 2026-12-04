#!/usr/bin/env python3
"""Build and run android/tools/compat_mman_check.c against switch/compat/compat_mman.c and compat_uio.c."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCES = (ROOT / "android/tools/compat_mman_check.c", ROOT / "switch/compat/compat_mman.c",
           ROOT / "switch/compat/compat_uio.c")
SUCCESS_TEXT = "compat_mman checks passed"


def find_compiler():
    for name in ("cc", "clang", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    sys.exit("no C compiler (cc/clang/gcc) found")


def build(compiler, output):
    command = [compiler, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-D_GNU_SOURCE",
               "-I" + str(ROOT / "switch/compat/include"), *map(str, SOURCES), "-o", str(output), "-lpthread"]
    return subprocess.run(command, capture_output=True, text=True)


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as folder:
        output = Path(folder) / "compat_mman_check"
        built = build(compiler, output)
        if built.returncode != 0:
            sys.exit("build failed:\n" + built.stderr)
        ran = subprocess.run([str(output)], capture_output=True, text=True)
    print(ran.stdout, end="")
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit("compat_mman check failed:\n" + ran.stderr)
    print("PASS " + SUCCESS_TEXT)


if __name__ == "__main__":
    main()
