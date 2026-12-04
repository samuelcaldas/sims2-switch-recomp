#!/usr/bin/env python3
"""Check that android/host/memory.c reaches guest memory only through guest_mem.

1. No raw mmap/munmap/mprotect/madvise call in memory.c, except inside regions
   marked GUEST_MEM_SEGMENTED_BEGIN/END that sit directly in a
   `#if VOID_GUEST_SEGMENTED` branch (the ARM32 per-allocation mappings the
   guest_mem interface cannot express).
2. android/tools/heap_check.c and android/tools/guest_mem_routing_probe.c,
   which compile memory.c in, are built with the host compiler for the
   x86_64 VOID_DESKTOP_TEST window and must print PASS.
3. With an arm-linux-gnueabi cc1/as/ld and qemu-arm on the host, both are also
   built for ARM32 (VOID_GUEST_SEGMENTED) and run under qemu-arm; otherwise
   that step is reported as skipped, never as passed.
4. tools/check_guest_mem.py.
    python3 tools/check_guest_mem_routing.py"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MEMORY = ROOT / 'android/host/memory.c'
BACKEND = ROOT / 'android/host/guest_mem_posix.c'
PROGRAMS = (ROOT / 'android/tools/heap_check.c', ROOT / 'android/tools/guest_mem_routing_probe.c')
DLMALLOC = ROOT / 'reference/dlmalloc/doc/dlalloc-2.8.6/malloc.c'
RAW_CALL = re.compile(r'\b(mmap|munmap|mprotect|madvise)\(')
BEGIN_MARK = 'GUEST_MEM_SEGMENTED_BEGIN'
END_MARK = 'GUEST_MEM_SEGMENTED_END'
SEGMENTED_IF = re.compile(r'^\s*#\s*if\s+VOID_GUEST_SEGMENTED\s*$')
HOST_FLAGS = ['-O2', '-std=gnu11', '-DVOID_DESKTOP_TEST', '-fno-strict-aliasing', '-fwrapv', '-w', '-pthread',
              '-I' + str(ROOT / 'android/runtime'), '-I' + str(ROOT / 'android/host')]
ARM_GCC = Path('/usr/lib/gcc-cross/arm-linux-gnueabi/15')
ARM_LIBC = Path('/usr/arm-linux-gnueabi/lib')
ARM_CC1 = Path('/usr/libexec/gcc-cross/arm-linux-gnueabi/15/cc1')
ARM_TOOLS = ('arm-linux-gnueabi-cpp-15', 'arm-linux-gnueabi-as', 'arm-linux-gnueabi-ld', 'qemu-arm')
RUN_TIMEOUT = 1800


def branch_is_segmented(stack):
    return bool(stack) and stack[-1] == 'segmented'


def preprocessor_step(line, stack):
    """Track which #if branch a line sits in: 'segmented' only for the true
    branch of `#if VOID_GUEST_SEGMENTED`."""
    stripped = line.strip()
    if SEGMENTED_IF.match(line):
        stack.append('segmented')
    elif re.match(r'#\s*if', stripped):
        stack.append('other')
    elif re.match(r'#\s*(else|elif)', stripped) and stack:
        stack[-1] = 'other'
    elif re.match(r'#\s*endif', stripped) and stack:
        stack.pop()


def raw_call_violations(text):
    violations, stack, region = [], [], False
    for number, line in enumerate(text.splitlines(), 1):
        preprocessor_step(line, stack)
        if BEGIN_MARK in line:
            if region or not branch_is_segmented(stack):
                violations.append(f'{number}: {BEGIN_MARK} outside a #if VOID_GUEST_SEGMENTED branch')
            region = True
            continue
        if END_MARK in line:
            region = False
            continue
        if region and not branch_is_segmented(stack):
            violations.append(f'{number}: segmented region leaves its #if VOID_GUEST_SEGMENTED branch')
        code = line.split('//')[0]
        if RAW_CALL.search(code) and not region and not code.lstrip().startswith(('*', '/*')):
            violations.append(f'{number}: {line.strip()}')
    if region:
        violations.append(f'unterminated {BEGIN_MARK}')
    return violations


def require_pass(label, ran):
    tail = '\n'.join(ran.stdout.strip().splitlines()[-4:])
    print(f'{label}: exit {ran.returncode}\n{tail}')
    if ran.returncode != 0 or not ran.stdout.rstrip().endswith('PASS'):
        sys.exit(f'{label} failed')


def build_host(compiler, program, output):
    command = [compiler, *HOST_FLAGS, str(program), str(BACKEND), '-o', str(output)]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode != 0:
        sys.exit(f'{program.name}: host build failed:\n{built.stderr.strip()}')


def run_host(work):
    compiler = next((shutil.which(n) for n in ('cc', 'gcc', 'clang') if shutil.which(n)), None)
    if not compiler:
        sys.exit('no host C compiler (cc/gcc/clang) found')
    for program in PROGRAMS:
        binary = work / (program.stem + '.x86_64')
        build_host(compiler, program, binary)
        require_pass(f'{program.stem} (x86_64 window)',
                     subprocess.run([str(binary)], capture_output=True, text=True, timeout=RUN_TIMEOUT))


def arm_available():
    return ARM_CC1.is_file() and ARM_LIBC.is_dir() and all(shutil.which(t) for t in ARM_TOOLS)


def arm_object(source, work):
    stem = work / (source.stem + '.arm')
    subprocess.run(['arm-linux-gnueabi-cpp-15', '-std=gnu11', '-DVOID_DESKTOP_TEST', '-w',
                    '-I' + str(ROOT / 'android/runtime'), '-I' + str(ROOT / 'android/host'),
                    str(source), '-o', f'{stem}.i'], check=True)
    subprocess.run([str(ARM_CC1), '-quiet', '-O2', '-std=gnu11', '-w', '-fpreprocessed', f'{stem}.i',
                    '-o', f'{stem}.s'], check=True)
    subprocess.run(['arm-linux-gnueabi-as', f'{stem}.s', '-o', f'{stem}.o'], check=True)
    return f'{stem}.o'


def build_arm(program, work):
    objects = [arm_object(program, work), arm_object(BACKEND, work)]
    output = work / (program.stem + '.arm')
    subprocess.run(['arm-linux-gnueabi-ld', '-static', '-o', str(output), str(ARM_LIBC / 'crt1.o'),
                    str(ARM_LIBC / 'crti.o'), str(ARM_GCC / 'crtbeginT.o'), *objects, '-L' + str(ARM_GCC),
                    '-L' + str(ARM_LIBC), '--start-group', '-lc', '-lgcc', '-lgcc_eh', '-lm', '--end-group',
                    str(ARM_GCC / 'crtend.o'), str(ARM_LIBC / 'crtn.o')], check=True)
    return output


def run_arm(work):
    if not arm_available():
        print('SKIPPED: ARM32 segmented build (arm-linux-gnueabi cc1/as/ld or qemu-arm missing) - not run')
        return
    for program in PROGRAMS:
        binary = build_arm(program, work)
        require_pass(f'{program.stem} (ARM32 segmented, qemu-arm)',
                     subprocess.run(['qemu-arm', str(binary)], capture_output=True, text=True, timeout=RUN_TIMEOUT))


def main():
    violations = raw_call_violations(MEMORY.read_text(encoding='utf-8'))
    if violations:
        sys.exit('raw guest mapping calls in memory.c:\n  ' + '\n  '.join(violations))
    print('memory.c: no raw mmap/munmap/mprotect/madvise outside marked segmented regions')
    if not DLMALLOC.is_file():
        sys.exit('dlmalloc missing: git submodule update --init reference/dlmalloc && '
                 'python3 tools/prepare_dependencies.py dlmalloc')
    with tempfile.TemporaryDirectory() as tmp:
        run_host(Path(tmp))
        run_arm(Path(tmp))
    subprocess.run([sys.executable, str(ROOT / 'tools/check_guest_mem.py')], check=True)
    print('guest_mem routing checks passed')


if __name__ == '__main__':
    main()
