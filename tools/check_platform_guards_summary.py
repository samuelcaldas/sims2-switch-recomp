#!/usr/bin/env python3
"""Test the summary and --require-identity behaviour of check_platform_guards.py."""
import contextlib
import importlib.util
import io
import sys
from pathlib import Path

SCRIPT = Path(__file__).resolve().with_name('check_platform_guards.py')


def load_module():
    spec = importlib.util.spec_from_file_location('check_platform_guards', SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run_main(statuses, argv):
    module = load_module()
    names = [f'android/host/f{i}.c' for i in range(len(statuses))]
    results = dict(zip(names, statuses))
    module.find_offenders = lambda: []
    module.find_compiler = lambda: 'cc'
    module.changed_files = lambda base: names
    module.check_identity = lambda compiler, base, name, extra: (results[name], f'{results[name]}: {name}')
    output = io.StringIO()
    with contextlib.redirect_stdout(output):
        code = module.main(argv)
    return code, output.getvalue().strip().splitlines()[-1]


def expect(label, actual, wanted):
    if actual != wanted:
        sys.exit(f'FAIL {label}: got {actual!r}, wanted {wanted!r}')


def main():
    expect('all skipped', run_main(['skipped'] * 2, ['--base', 'X']),
           (0, 'PASS (2 identity checks SKIPPED, not verified)'))
    expect('require-identity with skip', run_main(['ok', 'skipped'], ['--base', 'X', '--require-identity'])[0], 1)
    expect('none skipped', run_main(['ok'] * 2, ['--base', 'X', '--require-identity']),
           (0, 'PASS (all 2 identity checks verified)'))
    expect('identity failure', run_main(['failed'], ['--base', 'X'])[0], 1)
    print('platform guard summary OK')


if __name__ == '__main__':
    main()
