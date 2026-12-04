#!/usr/bin/env python3
"""Check that android/host/*.c use platform.h instead of raw __ANDROID__ guards.

Scan: __ANDROID__ must not appear in android/host/*.c except in the allowed files.
Identity (--base REV): for each android/host/*.c changed since REV, the Android
preprocessor output of the old and new file must be identical. Files that cannot be
preprocessed on this host are reported as SKIPPED, never as verified.
"""
import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HOST_DIR = ROOT / 'android/host'
ALLOWED = {'android_main.c', 'audio.c', 'perf_hint.c'}
RAW_GUARD = '__ANDROID__'
INCLUDE_DIRS = ('tools/desktop/include', 'android/runtime', 'android/host')
LINE_MARKER = re.compile(r'^\s*#\s*\d+\s+"')


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def find_offenders():
    offenders = []
    for path in sorted(HOST_DIR.glob('*.c')):
        if path.name in ALLOWED:
            continue
        for number, line in enumerate(path.read_text(errors='replace').splitlines(), 1):
            if RAW_GUARD in line:
                offenders.append(f'{path.relative_to(ROOT)}:{number}: {line.strip()}')
    return offenders


def git_output(*args):
    result = subprocess.run(['git', *args], cwd=ROOT, capture_output=True)
    if result.returncode:
        sys.exit('git %s failed: %s' % (' '.join(args), result.stderr.decode(errors='replace').strip()))
    return result.stdout


def changed_files(base):
    names = git_output('diff', '--name-only', base, '--', 'android/host/*.c').decode().split()
    return [name for name in names if (ROOT / name).exists()]


def first_error(stderr):
    for line in stderr.splitlines():
        if 'error' in line:
            return line.strip()
    return 'preprocessor failed'


def preprocess(compiler, source, extra_args):
    command = [compiler, '-E', '-P', '-D__ANDROID__', *extra_args, '-x', 'c', '-',
               *('-I' + d for d in INCLUDE_DIRS)]
    result = subprocess.run(command, cwd=ROOT, input=source, capture_output=True)
    if result.returncode:
        return None, first_error(result.stderr.decode(errors='replace'))
    lines = result.stdout.decode(errors='replace').splitlines()
    return [line for line in lines if not LINE_MARKER.match(line)], None


def check_identity(compiler, base, name, extra_args):
    old, old_reason = preprocess(compiler, git_output('show', f'{base}:{name}'), extra_args)
    new, new_reason = preprocess(compiler, (ROOT / name).read_bytes(), extra_args)
    reason = old_reason or new_reason
    if reason:
        return 'skipped', f'SKIPPED identity check: {name}: {reason}'
    if old != new:
        return 'failed', f'FAIL identity: {name}: Android preprocessed output differs from {base}'
    return 'ok', f'ok identity: {name}'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', help='git revision to compare Android preprocessor output against')
    parser.add_argument('--cpp-arg', action='append', default=[],
                        help='extra preprocessor argument (e.g. -I<ndk stubs>); repeatable')
    args = parser.parse_args()
    base = args.base
    offenders = find_offenders()
    for offender in offenders:
        print('FAIL raw __ANDROID__ guard: ' + offender)
    failed = bool(offenders)
    if base:
        compiler = find_compiler()
        for name in changed_files(base):
            status, message = check_identity(compiler, base, name, args.cpp_arg)
            print(message)
            failed = failed or status == 'failed'
    print('FAIL' if failed else 'PASS')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
