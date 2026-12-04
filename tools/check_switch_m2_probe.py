#!/usr/bin/env python3
"""Check the Switch M2 probe: host-test the line formatter, assert the probe prints every key."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROBE_SOURCE = ROOT / 'switch/probe/src'
CHECK_SOURCE = ROOT / 'android/tools/probe_format_check.c'
SUCCESS_TEXT = 'probe_format checks passed'
# Region lines are built by probe_format_region(name), so their keys appear as quoted names.
REQUIRED_KEYS = (
    '"aslr"', '"alias"', 'PROBE system_resource_total=', 'PROBE applet_type=',
    'PROBE candidate_base=0x2000000000', 'PROBE reserve_bookkeeping=', 'PROBE map_physical=',
    'PROBE done', 'SIMS2_SWITCH_BOOT_OK',
)


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def run_formatter_test(compiler):
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / 'probe_format_check'
        command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                   '-I' + str(PROBE_SOURCE), str(CHECK_SOURCE),
                   str(PROBE_SOURCE / 'probe_format.c'), '-o', str(binary)]
        build = subprocess.run(command, capture_output=True, text=True)
        assert build.returncode == 0, 'compile failed:\n' + build.stderr
        result = subprocess.run([str(binary)], capture_output=True, text=True)
        assert result.returncode == 0, 'test failed:\n' + result.stdout + result.stderr
        assert SUCCESS_TEXT in result.stdout, 'missing success text'


def check_probe_keys():
    text = (PROBE_SOURCE / 'probe_window.c').read_text()
    missing = [key for key in REQUIRED_KEYS if key not in text]
    assert not missing, 'probe_window.c lacks: %s' % missing


def main():
    run_formatter_test(find_compiler())
    check_probe_keys()
    print('switch m2 probe checks passed')


if __name__ == '__main__':
    main()
