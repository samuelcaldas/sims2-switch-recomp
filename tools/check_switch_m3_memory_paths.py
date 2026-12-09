#!/usr/bin/env python3
"""Check that android/host/memory.c has no raw mapping call after preprocessing (aarch64 layout).

Runs the host preprocess (x86_64 desktop is VOID_GUEST_SEGMENTED 0 like aarch64) and, in Docker,
the aarch64-none-elf-gcc preprocess with the Switch defines. The Docker part prints SKIPPED
(never a pass) when Docker is unusable.
"""
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

import switch_toolchain  # noqa: E402

MEMORY = "android/host/memory.c"
COMPAT_DECLARATION = re.compile(r"^(?:int |void \*)compat_\w+\(.*\);$")
RAW_CALL = re.compile(r"\b(?:compat_)?(mmap|munmap|mprotect|madvise)\s*\(")
HOST_COMMAND = ["cc", "-E", "-P", "-DVOID_DESKTOP_TEST", "-D_GNU_SOURCE", "-Itools/desktop/include",
                "-Iandroid/runtime", "-Iandroid/host", MEMORY]
SWITCH_COMMAND = ["aarch64-none-elf-gcc", "-E", "-P", "-D__SWITCH__", "-DVOID_GUEST_BASE_RUNTIME",
                  "-D_GNU_SOURCE", "-I/src/switch/compat/include", "-I/src/android/runtime", "-I/src/android/host", "-I/src/switch/runtime", "-I/src/switch/platform",
                  "-idirafter", "/stubs", "/src/" + MEMORY]
# Empty stand-ins for POSIX headers newlib lacks until a switch/compat shim exists (sys/mman.h is real now; its macros rename calls to compat_*, which RAW_CALL still catches) (idirafter: real ones win).
STUB_HEADERS = ("sys/prctl.h",)
TOOLCHAIN_PATH = "/opt/devkitpro/devkitA64/bin:/usr/local/bin:/usr/bin:/bin"
TYPES_HEADER = ROOT / "android/runtime/recomp_types.h"
AARCH64_BLOCK = re.compile(r"#if defined\(__aarch64__\).*?#elif defined\(__arm__\)", re.S)
SEGMENTED_OFF = "#define VOID_GUEST_SEGMENTED 0"


def raw_mapping_calls(preprocessed_text):
    """Return the preprocessed lines that call mmap/munmap/mprotect/madvise (extern declarations excluded)."""
    lines = (line.strip() for line in preprocessed_text.splitlines())
    return [line for line in lines if RAW_CALL.search(line) and not line.startswith("extern")
            and not COMPAT_DECLARATION.match(line)]


def aarch64_is_not_segmented(header_text):
    block = AARCH64_BLOCK.search(header_text)
    return block is not None and SEGMENTED_OFF in block.group(0)


class RawMappingCallTests(unittest.TestCase):
    def test_call_is_reported(self):
        self.assertEqual(raw_mapping_calls("int f(void){ return mmap(0, 1, 0, 0, -1, 0) != 0; }"),
                         ["int f(void){ return mmap(0, 1, 0, 0, -1, 0) != 0; }"])

    def test_extern_declaration_is_not_reported(self):
        self.assertEqual(raw_mapping_calls("extern void *mmap (void *__addr, size_t __len);"), [])

    def test_each_name_is_detected(self):
        for name in ("munmap", "mprotect", "madvise"):
            self.assertEqual(len(raw_mapping_calls("  x = %s (a, b);" % name)), 1)

    def test_empty_text_has_no_calls(self):
        self.assertEqual(raw_mapping_calls(""), [])

    def test_compat_declaration_is_not_reported(self):
        self.assertEqual(raw_mapping_calls("int compat_munmap(void *address, size_t length);"), [])

    def test_return_of_compat_call_is_reported(self):
        self.assertEqual(len(raw_mapping_calls("return compat_munmap(a, b);")), 1)

    def test_renamed_compat_call_is_reported(self):
        self.assertEqual(len(raw_mapping_calls("  x = compat_mmap(a, b);")), 1)

    def test_names_that_only_contain_the_word_are_ignored(self):
        self.assertEqual(raw_mapping_calls("guest_mmap(a); my_munmap (b);"), [])


class LayoutTests(unittest.TestCase):
    def test_aarch64_selects_non_segmented(self):
        self.assertTrue(aarch64_is_not_segmented(TYPES_HEADER.read_text()))


def preprocess_host():
    done = subprocess.run(HOST_COMMAND, cwd=ROOT, capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit("host preprocess failed:\n" + done.stderr.strip())
    return done.stdout


def docker_unavailable_reason(context):
    try:
        switch_toolchain.require_docker(context)
    except SystemExit as error:
        return str(error)
    return ""


def write_stub_headers(directory):
    for name in STUB_HEADERS:
        stub = Path(directory) / name
        stub.parent.mkdir(parents=True, exist_ok=True)
        stub.write_text("")


def preprocess_switch(context):
    with tempfile.TemporaryDirectory() as stubs:
        write_stub_headers(stubs)
        return run_switch_preprocess(context, stubs)


def run_switch_preprocess(context, stubs):
    compose = ROOT / "docker" / "switch" / "toolchain" / "compose.yml"
    command = ["docker", "--context", context, "compose", "-f", str(compose),
               "run", "--rm", "--no-deps", "-e", "PATH=" + TOOLCHAIN_PATH,
               "-v", "%s:/src:ro" % ROOT, "-v", "%s:/stubs:ro" % stubs,
               "toolchain", *SWITCH_COMMAND]
    env = dict(os.environ, SIMS2_UID=str(os.getuid()), SIMS2_GID=str(os.getgid()))
    done = subprocess.run(command, capture_output=True, text=True, env=env)
    if done.returncode != 0:
        raise SystemExit("switch preprocess failed:\n" + done.stderr.strip())
    return done.stdout


def report_calls(label, text):
    calls = raw_mapping_calls(text)
    for call in calls:
        print("FAIL %s: raw mapping call: %s" % (label, call))
    return len(calls)


def main():
    suite = unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__])
    if not unittest.TextTestRunner(verbosity=1).run(suite).wasSuccessful():
        return 1
    failures = report_calls("host preprocess", preprocess_host())
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", switch_toolchain.DEFAULT_CONTEXT)
    reason = docker_unavailable_reason(context)
    if reason:
        print("SKIPPED aarch64 preprocess: " + reason)
        return 1 if failures else 0
    failures += report_calls("aarch64 preprocess", preprocess_switch(context))
    print("PASS no raw mapping call in preprocessed memory.c" if not failures else "FAIL")
    return 1 if failures else 0

if __name__ == "__main__":
    sys.exit(main())
