#!/usr/bin/env python3
"""Check ADDR() in android/runtime/recomp_types.h: constant base by default, runtime base on Switch only."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
INCLUDE = ROOT / 'android/runtime'
CONSTANT_SOURCE = '''
#include "recomp_types.h"
_Static_assert(VOID_GUEST_BASE == 0x2000000000ull, "default base stays a compile-time constant");
_Static_assert(ADDR(0x10u) == 0x2000000010ull, "ADDR folds the constant");
int main(void) { return 0; }
'''
RUNTIME_SOURCE = '''
#include "recomp_types.h"
#include <assert.h>
uintptr_t g_void_guest_base;
int main(void)
{
    g_void_guest_base = (uintptr_t)0x400000000ull;
    assert(ADDR(0x10u) == (uintptr_t)0x400000010ull);
    assert(GVA((void *)(uintptr_t)0x400000020ull) == 0x20u);
    g_void_guest_base = (uintptr_t)0x500000000ull;
    assert(ADDR(0xffffffffu) == (uintptr_t)0x5ffffffffull);
    return 0;
}
'''
# Desktop test on x86_64 stands in for AArch64 (the header accepts it); __SWITCH__ is only a marker here.
HOST = ('-DVOID_DESKTOP_TEST', '-I' + str(INCLUDE), '-UNDEBUG')
CASES = (
    ('constant default (Android and desktop)', CONSTANT_SOURCE, HOST, None),
    ('runtime base on Switch', RUNTIME_SOURCE, HOST + ('-D__SWITCH__', '-DVOID_GUEST_BASE_RUNTIME'), 'run'),
    ('runtime base rejected off Switch', CONSTANT_SOURCE, HOST + ('-DVOID_GUEST_BASE_RUNTIME',), 'error'),
)


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def run_case(compiler, label, source, flags, mode, workdir):
    path = workdir / 'case.c'
    path.write_text(source)
    binary = workdir / 'case'
    built = subprocess.run([compiler, '-std=gnu11', *flags, str(path), '-o', str(binary), '-lm', '-O2', '-ffunction-sections', '-Wl,--gc-sections'],
                           capture_output=True, text=True)
    if mode == 'error':
        ok = built.returncode != 0 and 'VOID_GUEST_BASE_RUNTIME is Switch only' in built.stderr
        return None if ok else '%s: expected the Switch-only #error, got: %s' % (label, built.stderr.strip()[:300])
    if built.returncode != 0:
        return '%s: compile failed: %s' % (label, built.stderr.strip()[:400])
    if mode == 'run' and subprocess.run([str(binary)]).returncode != 0:
        return '%s: run failed' % label
    return None


def main():
    compiler = find_compiler()
    failures = []
    with tempfile.TemporaryDirectory() as tmp:
        for label, source, flags, mode in CASES:
            failure = run_case(compiler, label, source, flags, mode, Path(tmp))
            if failure:
                failures.append(failure)
    if failures:
        sys.exit('\n'.join(failures))
    print('switch runtime base checks passed')


if __name__ == '__main__':
    main()
