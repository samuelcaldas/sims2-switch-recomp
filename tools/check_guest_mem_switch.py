#!/usr/bin/env python3
"""Build and run android/tools/guest_mem_switch_check.c against the Switch guest_mem backend."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / 'switch/platform'
SOURCES = (ROOT / 'android/tools/guest_mem_switch_check.c',
           PLATFORM / 'guest_mem_switch.c', PLATFORM / 'page_pool.c', PLATFORM / 'page_bitmap.c')
SUCCESS_TEXT = 'guest_mem_switch checks passed'
MODES = ((), ('small-pool',))  # the second run binds a pool smaller than the object cap


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def build(compiler, output):
    command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror',
               '-I' + str(PLATFORM), *map(str, SOURCES), '-o', str(output)]
    return subprocess.run(command, capture_output=True, text=True)


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'guest_mem_switch_check'
        built = build(compiler, probe)
        if built.returncode != 0:
            sys.exit('compile failed:\n' + built.stderr.strip())
        for mode in MODES:
            ran = subprocess.run([str(probe), *mode], capture_output=True, text=True)
            sys.stdout.write(ran.stdout)
            sys.stderr.write(ran.stderr)
            if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
                sys.exit(f'guest_mem_switch check {" ".join(mode) or "default"} failed (exit {ran.returncode})')


if __name__ == '__main__':
    main()
