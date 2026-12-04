#!/usr/bin/env python3
"""Check the Switch M3 probe: host-test the line formatter, assert the probe prints every key."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROBE_SOURCE = ROOT / 'switch/probe_m3/src'
CHECK_SOURCE = ROOT / 'android/tools/probe_m3_format_check.c'
SUCCESS_TEXT = 'probe_m3_format checks passed'
PROBE_KEYS = (
    'sdmc_exe_size', 'sdmc_dll_size', 'userdata_writable', 'sdmc_opendir', 'sdmc_join_stat',
    'sdmc_fopen_write', 'code_memory_handles', 'code_memory_first_fail', 'chunk_map',
    'pthread_stack_depth_mib', 'tls_pthread', 'tls_libnx', 'thread_null_stack_rc',
    'thread_null_stack_sz', 'pthread_symbols',
)
REQUIRED_TEXT = ('PROBE3 done', 'SIMS2_SWITCH_BOOT_OK', 'svcCreateCodeMemory', 'threadCreate',
                 'pthread_attr_setstacksize', 'virtmemFindAslr', 'svcCloseHandle')


def find_compiler():
    for name in ('cc', 'clang', 'gcc'):
        path = shutil.which(name)
        if path:
            return path
    sys.exit('no C compiler (cc/clang/gcc) found')


def run_formatter_test(compiler):
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / 'probe_m3_format_check'
        command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                   '-I' + str(PROBE_SOURCE), str(CHECK_SOURCE),
                   str(PROBE_SOURCE / 'probe_m3_format.c'), '-o', str(binary)]
        build = subprocess.run(command, capture_output=True, text=True)
        assert build.returncode == 0, 'compile failed:\n' + build.stderr
        result = subprocess.run([str(binary)], capture_output=True, text=True)
        assert result.returncode == 0, 'test failed:\n' + result.stdout + result.stderr
        assert SUCCESS_TEXT in result.stdout, 'missing success text'


def check_probe_keys(text):
    missing = [key for key in PROBE_KEYS if '"%s"' % key not in text]
    assert not missing, 'probe_m3.c lacks keys: %s' % missing
    missing = [item for item in REQUIRED_TEXT if item not in text]
    assert not missing, 'probe_m3.c lacks: %s' % missing


def check_game_path_not_opened(text):
    for number, line in enumerate(text.splitlines(), 1):
        opens = re.search(r'\b(fopen|open|fopen_read)\s*\(', line)
        assert not (opens and 'game' in line.lower()), \
            'probe_m3.c:%d opens a path under game' % number


def check_handles_closed_in_loop(text):
    assert re.search(r'for\s*\([^)]*\)[^;{]*\{?[^}]*svcCloseHandle', text, re.S), \
        'probe_m3.c does not close handles in a loop'


def main():
    run_formatter_test(find_compiler())
    text = (PROBE_SOURCE / 'probe_m3.c').read_text()
    check_probe_keys(text)
    check_game_path_not_opened(text)
    check_handles_closed_in_loop(text)
    print('switch m3 probe checks passed')


if __name__ == '__main__':
    try:
        main()
    except AssertionError as error:
        print('FAIL: %s' % error)
        sys.exit(1)
