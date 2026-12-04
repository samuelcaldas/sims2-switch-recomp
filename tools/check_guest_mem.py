#!/usr/bin/env python3
"""Build and run android/tools/guest_mem_check.c against the POSIX guest memory backend."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'android/host'
SOURCES = (ROOT / 'android/tools/guest_mem_check.c', HOST / 'guest_mem_posix.c')
SUCCESS_TEXT = 'guest_mem checks passed'


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def build(compiler, output):
    command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-pthread',
               '-I' + str(HOST), *map(str, SOURCES), '-o', str(output)]
    return subprocess.run(command, capture_output=True, text=True)


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'guest_mem_check'
        built = build(compiler, probe)
        if built.returncode != 0:
            sys.exit('compile failed:\n' + built.stderr.strip())
        ran = subprocess.run([str(probe)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit(f'guest_mem check failed (exit {ran.returncode})')


if __name__ == '__main__':
    main()
