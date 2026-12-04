#!/usr/bin/env python3
"""Build and run android/tools/page_pool_check.c against switch/platform/page_pool.c."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / 'switch/platform'
SOURCES = (ROOT / 'android/tools/page_pool_check.c', PLATFORM / 'page_pool.c')
SUCCESS_TEXT = 'page_pool checks passed'
HEADER = PLATFORM / 'page_pool.h'
REQUIRED_COMMENT_TEXT = 'svcMapPhysicalMemory'
FORBIDDEN_COMMENT_TEXT = 'svcMapMemory'


def check_header_comment():
    text = HEADER.read_text()
    if REQUIRED_COMMENT_TEXT not in text:
        sys.exit(f'{HEADER.name} must mention {REQUIRED_COMMENT_TEXT}')
    if FORBIDDEN_COMMENT_TEXT in text:
        sys.exit(f'{HEADER.name} must not mention {FORBIDDEN_COMMENT_TEXT}')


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
    check_header_comment()
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'page_pool_check'
        built = build(compiler, probe)
        if built.returncode != 0:
            sys.exit('compile failed:\n' + built.stderr.strip())
        ran = subprocess.run([str(probe)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    sys.stderr.write(ran.stderr)
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit(f'page_pool check failed (exit {ran.returncode})')


if __name__ == '__main__':
    main()
