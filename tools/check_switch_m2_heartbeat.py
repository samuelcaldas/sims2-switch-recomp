#!/usr/bin/env python3
"""Build and run the heartbeat host checks; verify main.c runs the heartbeat only after a passing self-test."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / 'android/tools/heartbeat_check.c'
SOURCE = ROOT / 'switch/src/heartbeat.c'
MAIN = ROOT / 'switch/src/main.c'
INCLUDE = ROOT / 'switch/src'
SUCCESS_TEXT = 'heartbeat checks passed'


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def run_host_test(compiler, directory):
    missing = [str(path) for path in (TEST, SOURCE) if not path.is_file()]
    if missing:
        sys.exit('missing files: ' + ', '.join(missing))
    binary = Path(directory) / 'heartbeat_check'
    command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-UNDEBUG',
               '-I' + str(INCLUDE), str(TEST), str(SOURCE), '-o', str(binary)]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode != 0:
        sys.exit('compile failed:\n' + built.stderr.strip())
    ran = subprocess.run([str(binary)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    sys.stderr.write(ran.stderr)
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit('heartbeat_check failed (exit %d)' % ran.returncode)


def check_main_guard():
    if not MAIN.is_file():
        sys.exit('missing ' + str(MAIN))
    text = MAIN.read_text()
    selftest = re.search(r'\bwindow_selftest_run\s*\(', text)
    heartbeat = re.search(r'\bheartbeat_run\s*\(', text)
    if selftest is None or heartbeat is None:
        sys.exit('main.c must call window_selftest_run and heartbeat_run')
    if heartbeat.start() < selftest.start():
        sys.exit('main.c calls heartbeat_run before window_selftest_run')
    guarded = re.search(r'window_selftest_run\s*\([^;]*\)\s*(!=\s*0|==\s*0)', text)
    if guarded is None:
        sys.exit('main.c must compare the window_selftest_run return value with 0')


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as directory:
        run_host_test(compiler, directory)
    check_main_guard()
    print('switch m2 heartbeat checks passed')


if __name__ == '__main__':
    main()
