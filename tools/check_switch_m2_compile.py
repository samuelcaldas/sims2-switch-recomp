#!/usr/bin/env python3
"""Host-test the libnx svc adapter, then compile the M2 platform sources under devkitA64 in Docker."""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / 'switch/platform'
HOST_TEST = ROOT / 'android/tools/svc_port_libnx_check.c'
STUB_INCLUDE = ROOT / 'android/tools/fixtures/libnx_stub'
ADAPTER = PLATFORM / 'svc_port_libnx.c'
DEVICE_SOURCES = ('svc_port_libnx.c', 'guest_mem_switch.c', 'page_pool.c', 'page_bitmap.c', 'window_placement.c',
                  'va_policy.c', 'pool_plan.c')
HOST_SUCCESS = 'svc_port_libnx checks passed'
DEVICE_FLAGS = ('-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -O2 -Wall -Werror '
                '-D__SWITCH__ -I/opt/devkitpro/libnx/include -I/src/switch/platform')
FORBIDDEN_TOKENS = ('stderr', 'fprintf')


def require_files():
    missing = [str(path) for path in (HOST_TEST, STUB_INCLUDE / 'switch.h',
               *(PLATFORM / name for name in DEVICE_SOURCES)) if not path.is_file()]
    if missing:
        sys.exit('missing files: ' + ', '.join(missing))


def check_no_stderr():
    text = ADAPTER.read_text()
    found = [token for token in FORBIDDEN_TOKENS if token in text]
    if found:
        sys.exit('svc_port_libnx.c references ' + ', '.join(found))


def run_host_test():
    compiler = next((shutil.which(n) for n in ('cc', 'clang', 'gcc') if shutil.which(n)), None)
    if not compiler:
        sys.exit('no C compiler (cc/clang/gcc) found')
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'svc_port_libnx_check'
        command = [compiler, '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-UNDEBUG',
                   '-I' + str(STUB_INCLUDE), '-I' + str(PLATFORM),
                   str(HOST_TEST), str(ADAPTER), str(PLATFORM / 'window_placement.c'), '-o', str(probe)]
        built = subprocess.run(command, capture_output=True, text=True)
        if built.returncode != 0:
            sys.exit('host compile failed:\n' + built.stderr.strip())
        ran = subprocess.run([str(probe)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    if ran.returncode != 0 or HOST_SUCCESS not in ran.stdout:
        sys.exit('host test failed (exit %d)\n%s' % (ran.returncode, ran.stderr))


def device_script():
    compiles = ' && '.join('aarch64-none-elf-gcc %s -c /src/switch/platform/%s -o /out/%s.o'
                           % (DEVICE_FLAGS, name, name) for name in DEVICE_SOURCES)
    return 'aarch64-none-elf-gcc --version | head -n 1 && ' + compiles


def run_device_compile(context, image):
    out_dir = Path('/tmp/switch-m2-compile')
    out_dir.mkdir(exist_ok=True)
    command = ['docker', '--context', context, 'run', '--rm',
               '-v', '%s:/src:ro' % ROOT, '-v', '%s:/out' % out_dir,
               '-e', 'PATH=/opt/devkitpro/devkitA64/bin:/usr/bin:/bin',
               image, 'sh', '-c', device_script()]
    result = subprocess.run(command, capture_output=True, text=True)
    sys.stdout.write(result.stdout)
    if result.returncode != 0:
        sys.exit('devkitA64 compile failed:\n' + result.stderr.strip())
    print('devkitA64 compile OK: ' + ', '.join(DEVICE_SOURCES))


def main():
    context = os.environ.get('SIMS2_DOCKER_CONTEXT', DEFAULT_CONTEXT)
    require_files()
    check_no_stderr()
    require_docker(context)
    run_host_test()
    run_device_compile(context, DEFAULT_IMAGE)


if __name__ == '__main__':
    main()
