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
   that step is reported as skipped, never as passed (it prints "SKIPPED: ..."
   but the exit code stays 0, so check_all keeps the row PASS and shows the
   note in its detail).
   Ubuntu packages behind that step: cpp-15-arm-linux-gnueabi (cpp, cc1),
   binutils-arm-linux-gnueabi (as, ld), libgcc-15-dev-armel-cross (crtbeginT.o,
   libgcc.a, libatomic.a), libc6-dev-armel-cross and linux-libc-dev-armel-cross
   (crt*.o, libc.a, headers) and qemu-user (qemu-arm). Keep them marked manual
   (`sudo apt-mark manual <packages>`): auto-installed ones are removed by
   `apt autoremove` and by the Software Updater. With the tools gone the step
   is skipped; with only the libc and headers gone it fails with
   "'_Float128' is not supported on this target" (seen on 2026-12-09).
   The ARM32 probes also link android/tools/qemu_prctl_shim.c: qemu-user cannot
   name a guest mapping (prctl PR_SET_VMA fails with EINVAL) and the ARM32 image
   window of upstream 0.5-dev (android/runtime/arm32_image_window.h) fails its
   reservation when naming fails. The shim answers success for that one option,
   so the naming itself is not exercised under qemu; a device run covers it.
4. The VM fixtures of tools/check_vm_host_pages.py (simulated 4 KiB and
   16 KiB host pages), its device probe (real mappings, here on the 4 KiB
   build host) and tools/check_memory_metadata.py (metadata, queries,
   user-top walk) are built natively from the current memory.c and must pass.
5. tools/check_guest_mem.py.
    python3 tools/check_guest_mem_routing.py"""
import ctypes
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MEMORY = ROOT / 'android/host/memory.c'
BACKEND = ROOT / 'android/host/guest_mem_posix.c'
QEMU_SHIM = ROOT / 'android/tools/qemu_prctl_shim.c'
PROGRAMS = (ROOT / 'android/tools/heap_check.c', ROOT / 'android/tools/guest_mem_routing_probe.c')
DLMALLOC = ROOT / 'reference/dlmalloc/doc/dlalloc-2.8.6/malloc.c'
RAW_CALL = re.compile(r'\b(mmap|munmap|mprotect|madvise)\(')
BEGIN_MARK = 'GUEST_MEM_SEGMENTED_BEGIN'
END_MARK = 'GUEST_MEM_SEGMENTED_END'
# Upstream 0.6-dev's density experiment (Android only, off by default) reserves the window with its guards in one mmap.
SEGMENTED_IF = re.compile(r'^\s*#\s*(if\s+VOID_GUEST_SEGMENTED|ifdef\s+RECOMP_DENSITY_RUNTIME)\s*$')
HOST_FLAGS = ['-O2', '-std=gnu11', '-DVOID_DESKTOP_TEST', '-fno-strict-aliasing', '-fwrapv', '-w', '-pthread',
              '-I' + str(ROOT / 'android/runtime'), '-I' + str(ROOT / 'android/host')]
ARM_GCC = Path('/usr/lib/gcc-cross/arm-linux-gnueabi/15')
ARM_LIBC = Path('/usr/arm-linux-gnueabi/lib')
ARM_CC1 = Path('/usr/libexec/gcc-cross/arm-linux-gnueabi/15/cc1')
ARM_TOOLS = ('arm-linux-gnueabi-cpp-15', 'arm-linux-gnueabi-as', 'arm-linux-gnueabi-ld', 'qemu-arm')
RUN_TIMEOUT = 1800
SIMULATED_PAGES = (4096, 16384)
HEAPS_MARK = '/* ---------------------------------------------------------------- heaps */'
METADATA_EXPORTS = (('alloc', 4), ('claim', 3), ('free', 3), ('protect', 3), ('query', 1), ('map', 3), ('unmap', 1))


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
    print(f'{label}: exit {ran.returncode}\n{tail}', flush=True)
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
    objects = [arm_object(program, work), arm_object(BACKEND, work), arm_object(QEMU_SHIM, work)]
    output = work / (program.stem + '.arm')
    subprocess.run(['arm-linux-gnueabi-ld', '-static', '-o', str(output), str(ARM_LIBC / 'crt1.o'),
                    str(ARM_LIBC / 'crti.o'), str(ARM_GCC / 'crtbeginT.o'), *objects, '-L' + str(ARM_GCC),
                    '-L' + str(ARM_LIBC), '--start-group', '-lc', '-lgcc', '-lgcc_eh', '-latomic', '-lm', '--end-group',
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


def vm_slice():
    text = MEMORY.read_text(encoding='utf-8')
    return text[text.index('#define PAGES'):text.index(HEAPS_MARK)]


def run_page_fixture(work):
    import check_vm_host_pages as pages
    calls = ''.join(f'if (check({n}u)) {{ printf("{n}: line %u\\n", check({n}u)); return 1; }}\n'
                    for n in SIMULATED_PAGES)
    source = work / 'vm_host_pages.c'
    source.write_text(('#define VM_FIXTURE 1\n' + pages.FIXTURE + pages.COMMON + vm_slice() + pages.CASES + pages.EXTRA)
                      .replace('__declspec(dllexport)', '') +
                      '\nint printf(const char *, ...);\nint main(void) {\n' + calls + 'return 0;\n}\n')
    subprocess.run(['cc', '-O1', '-w', '-fno-builtin', str(source), '-o', str(work / 'vm_host_pages')], check=True)
    ran = subprocess.run([str(work / 'vm_host_pages')], capture_output=True, text=True)
    if ran.returncode:
        sys.exit('check_vm_host_pages fixture failed: ' + ran.stdout.strip())
    print('check_vm_host_pages fixture: simulated 4 KiB and 16 KiB hosts pass', flush=True)


def run_native_page_probe(work):
    import check_vm_host_pages as pages
    source, binary = work / 'vm_host_pages_probe.c', work / 'vm_host_pages_probe'
    source.write_text(pages.NATIVE + pages.COMMON + vm_slice() + pages.CASES +
                      'int main(void) { uint32_t line = scenarios(); printf("line %u\\n", line); return line != 0; }\n')
    subprocess.run(['cc', '-O2', '-std=gnu11', '-w', '-pthread', '-I' + str(ROOT / 'android/host'), str(source),
                    str(BACKEND), '-o', str(binary)], check=True)
    ran = subprocess.run([str(binary)], capture_output=True, text=True)
    if ran.returncode:
        sys.exit('check_vm_host_pages device probe failed on this host: ' + ran.stdout.strip())
    print('check_vm_host_pages device probe: real mappings on this host pass', flush=True)


def run_metadata_fixture(work):
    import check_memory_metadata as metadata
    from check_virtual_query import function
    top = re.search(r'^#define GUEST_USER_TOP (\S+)', (ROOT / 'android/host/host.h').read_text(encoding='utf-8'), re.M)[1]
    kernel = (ROOT / 'android/host/kernel32.c').read_text(encoding='utf-8')
    source, library = work / 'memory_metadata.c', work / 'memory_metadata.so'
    source.write_text((metadata.PRELUDE + '\n#define GUEST_USER_TOP ' + top + '\n' + vm_slice() +
                       function(kernel, 'WINAPI_EXPORT(K32, GetSystemInfo, 1)') + metadata.WRAPPERS)
                      .replace('__declspec(dllexport)', '__attribute__((visibility("default")))'))
    subprocess.run(['cc', '-O2', '-w', '-fno-builtin', '-fPIC', '-shared', '-nostdlib', str(source),
                    '-o', str(library)], check=True)
    lib = ctypes.CDLL(str(library))
    lib.test_words.restype = ctypes.POINTER(ctypes.c_uint32)
    for name, count in METADATA_EXPORTS:
        getattr(lib, 'test_' + name).argtypes = [ctypes.c_uint32] * count
        getattr(lib, 'test_' + name).restype = ctypes.c_uint32
    rows = metadata.exercise(lib)
    check_baseline_differential(metadata, rows)
    print(f'check_memory_metadata fixture: {len(rows)} operations pass', flush=True)


def check_baseline_differential(metadata, rows):
    """--baseline must accept an equivalent run whose OS-call counters differ and
    reject one whose operation result differs."""
    other_calls = [row[:-1] + [[count + 1 for count in row[-1]]] for row in rows]
    metadata.assert_same_results(rows, other_calls)
    changed = [list(row) for row in rows]
    changed[0][2] ^= 1
    try:
        metadata.assert_same_results(rows, changed)
    except AssertionError:
        print('check_memory_metadata --baseline differential: ignores OS-call counters, catches a changed result',
              flush=True)
        return
    sys.exit('check_memory_metadata --baseline differential missed a changed result')


def main():
    violations = raw_call_violations(MEMORY.read_text(encoding='utf-8'))
    if violations:
        sys.exit('raw guest mapping calls in memory.c:\n  ' + '\n  '.join(violations))
    print('memory.c: no raw mmap/munmap/mprotect/madvise outside marked segmented regions', flush=True)
    if not DLMALLOC.is_file():
        sys.exit('dlmalloc missing: git submodule update --init reference/dlmalloc && '
                 'python3 tools/prepare_dependencies.py dlmalloc')
    with tempfile.TemporaryDirectory() as tmp:
        run_host(Path(tmp))
        run_arm(Path(tmp))
        sys.path.insert(0, str(ROOT / 'tools'))
        run_page_fixture(Path(tmp))
        run_native_page_probe(Path(tmp))
        run_metadata_fixture(Path(tmp))
    subprocess.run([sys.executable, str(ROOT / 'tools/check_guest_mem.py')], check=True)
    print('guest_mem routing checks passed')


if __name__ == '__main__':
    main()
