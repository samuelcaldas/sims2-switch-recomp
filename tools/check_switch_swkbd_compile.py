#!/usr/bin/env python3
"""Compile the libnx swkbd text_input adapter under devkitA64 in Docker (compile check only).

Not a behavioural test: whether swkbd opens in the homebrew takeover, in the emulator or on
hardware is UNVERIFIED. Needs docker (context from SIMS2_DOCKER_CONTEXT, default docker-dev).
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ("text_input_swkbd.c", "text_input.c")
FLAGS = ('-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -O2 -Wall -Wextra -Werror '
         '-D__SWITCH__ -I/opt/devkitpro/libnx/include -I/src/switch/app')


def device_script():
    compiles = ' && '.join('aarch64-none-elf-gcc %s -c /src/switch/app/%s -o /out/%s.o' % (FLAGS, name, name)
                           for name in SOURCES)
    return 'aarch64-none-elf-gcc --version | head -n 1 && ' + compiles


def main():
    context = os.environ.get('SIMS2_DOCKER_CONTEXT', DEFAULT_CONTEXT)
    missing = [name for name in SOURCES if not (ROOT / 'switch/app' / name).is_file()]
    if missing:
        sys.exit('missing files: ' + ', '.join(missing))
    require_docker(context)
    with tempfile.TemporaryDirectory() as out_dir:
        command = ['docker', '--context', context, 'run', '--rm', '-v', '%s:/src:ro' % ROOT, '-v', '%s:/out' % out_dir,
                   '-e', 'PATH=/opt/devkitpro/devkitA64/bin:/usr/bin:/bin', DEFAULT_IMAGE, 'sh', '-c', device_script()]
        result = subprocess.run(command, capture_output=True, text=True)
    sys.stdout.write(result.stdout)
    if result.returncode != 0:
        sys.exit('devkitA64 compile failed:\n' + result.stderr.strip())
    print('devkitA64 compile OK (compile check only, swkbd behaviour UNVERIFIED): ' + ', '.join(SOURCES))


if __name__ == '__main__':
    main()
