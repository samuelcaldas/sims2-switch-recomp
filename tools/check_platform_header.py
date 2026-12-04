#!/usr/bin/env python3
"""Check android/host/platform.h platform detection with the host C compiler."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'android/tools/platform_header_check.c'
INCLUDE = ROOT / 'android/host'

SUCCESS_CASES = (
    (('-D__ANDROID__',), 'android 100'),
    (('-D__SWITCH__',), 'switch 010'),
    (('-DVOID_DESKTOP_TEST',), 'desktop 001'),
)
ERROR_CASES = (
    (('-D__ANDROID__', '-D__SWITCH__'), 'multiple platforms'),
    (('-D__ANDROID__', '-DVOID_DESKTOP_TEST'), 'multiple platforms'),
    (('-D__SWITCH__', '-DVOID_DESKTOP_TEST'), 'multiple platforms'),
    (('-D__ANDROID__', '-D__SWITCH__', '-DVOID_DESKTOP_TEST'), 'multiple platforms'),
    ((), 'no platform'),
)


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def compile_case(compiler, defines, output):
    command = [compiler, '-I' + str(INCLUDE), *defines, str(SOURCE), '-o', str(output)]
    return subprocess.run(command, capture_output=True, text=True)


def check_success(compiler, defines, expected, workdir):
    output = workdir / 'probe'
    built = compile_case(compiler, defines, output)
    if built.returncode != 0:
        return f'{defines}: compile failed: {built.stderr.strip()}'
    ran = subprocess.run([str(output)], capture_output=True, text=True)
    actual = ran.stdout.strip()
    return None if actual == expected else f'{defines}: expected {expected!r}, got {actual!r}'


def check_error(compiler, defines, expected_text, workdir):
    built = compile_case(compiler, defines, workdir / 'probe')
    if built.returncode == 0:
        return f'{defines}: expected compile failure'
    return None if expected_text in built.stderr else f'{defines}: stderr lacks {expected_text!r}: {built.stderr.strip()}'


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as tmp:
        workdir = Path(tmp)
        failures = [check_success(compiler, d, e, workdir) for d, e in SUCCESS_CASES]
        failures += [check_error(compiler, d, e, workdir) for d, e in ERROR_CASES]
    failures = [f for f in failures if f]
    for failure in failures:
        print('FAIL', failure)
    if failures:
        sys.exit(1)
    print('platform header OK')


if __name__ == '__main__':
    main()
