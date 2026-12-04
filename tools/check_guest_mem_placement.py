#!/usr/bin/env python3
"""Build and run android/tools/window_placement_check.c against the pure placement validator."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCES = (ROOT / "android/tools/window_placement_check.c", ROOT / "switch/platform/window_placement.c")
SUCCESS_TEXT = 'window_placement checks passed'


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def build(compiler, output):
    command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-pthread',
               '-I' + str(ROOT / 'switch/platform'), *map(str, SOURCES), '-o', str(output)]
    return subprocess.run(command, capture_output=True, text=True)


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'window_placement_check'
        built = build(compiler, probe)
        if built.returncode != 0:
            sys.exit('compile failed:\n' + built.stderr.strip())
        ran = subprocess.run([str(probe)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit(f'window_placement check failed (exit {ran.returncode})')


if __name__ == '__main__':
    main()
