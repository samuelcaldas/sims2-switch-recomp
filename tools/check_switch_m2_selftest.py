#!/usr/bin/env python3
"""Build and run the window self-test host checks; verify main.c prints the boot marker first."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BACKEND = (ROOT / 'switch/platform/guest_mem_switch.c', ROOT / 'switch/platform/page_pool.c', ROOT / 'switch/platform/page_bitmap.c')
TESTS = ((ROOT / 'android/tools/window_checksum_check.c', BACKEND, 'window_checksum checks passed'),
         (ROOT / 'android/tools/window_selftest_check.c', BACKEND, 'window_selftest checks passed'))
SELFTEST = ROOT / 'switch/src/window_selftest.c'
MAIN = ROOT / 'switch/src/main.c'
BOOT_MARKER = 'SIMS2_SWITCH_BOOT_OK'
INCLUDES = (ROOT / 'switch/src', ROOT / 'switch/platform')


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def compile_test(compiler, test, extra_sources, directory):
    missing = [str(path) for path in (test, SELFTEST, *extra_sources) if not path.is_file()]
    if missing:
        sys.exit('missing files: ' + ', '.join(missing))
    binary = Path(directory) / test.stem
    command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-UNDEBUG',
               *('-I' + str(path) for path in INCLUDES),
               str(test), str(SELFTEST), *map(str, extra_sources), '-o', str(binary)]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode != 0:
        sys.exit('compile failed for %s:\n%s' % (test.name, built.stderr.strip()))
    return binary


def run_test(compiler, test, extra_sources, success_text, directory):
    binary = compile_test(compiler, test, extra_sources, directory)
    ran = subprocess.run([str(binary)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    sys.stderr.write(ran.stderr)
    if ran.returncode != 0 or success_text not in ran.stdout:
        sys.exit('%s failed (exit %d)' % (test.name, ran.returncode))


def check_main_order():
    if not MAIN.is_file():
        sys.exit('missing ' + str(MAIN))
    text = MAIN.read_text()
    marker = text.find(BOOT_MARKER)
    call = re.search(r'\bwindow_selftest_run\s*\(', text)
    if marker < 0 or call is None:
        sys.exit('main.c must contain %s and a window_selftest_run call' % BOOT_MARKER)
    if marker > call.start():
        sys.exit('main.c calls window_selftest_run before %s' % BOOT_MARKER)


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as directory:
        for test, extra_sources, success_text in TESTS:
            run_test(compiler, test, extra_sources, success_text, directory)
    check_main_order()
    print('switch m2 selftest checks passed')


if __name__ == '__main__':
    main()
