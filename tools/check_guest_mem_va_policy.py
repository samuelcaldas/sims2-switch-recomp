#!/usr/bin/env python3
"""Build and run android/tools/va_policy_check.c against switch/platform/va_policy.c (E16 placement policy).

Inputs: none. Environment: none. Output: stdout only (the check prints 'va_policy checks passed').
Example: python3 tools/check_guest_mem_va_policy.py
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / 'switch/platform'
SOURCES = (ROOT / 'android/tools/va_policy_check.c', PLATFORM / 'va_policy.c')
SUCCESS_TEXT = 'va_policy checks passed'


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
        probe = Path(tmp) / 'va_policy_check'
        built = build(compiler, probe)
        if built.returncode != 0:
            sys.exit('compile failed:\n' + built.stderr.strip())
        ran = subprocess.run([str(probe)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    sys.stderr.write(ran.stderr)
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit(f'va_policy check failed (exit {ran.returncode})')


if __name__ == '__main__':
    main()
