#!/usr/bin/env python3
"""Task 11a check: the patched generated variant of build_switch_generated.py.

Host unit tests use a fake builder. The docker part compiles one patched file and checks that the
native override shows as sub_A08264A0_lifted; it prints SKIPPED (never PASS) when docker or the main
checkout's generated/ is unusable, and never starts the full build.
"""
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

import build_switch_generated as tool  # noqa: E402
import switch_toolchain  # noqa: E402

OVERRIDDEN_SYMBOL = "sub_A08264A0"
DEFINITION = re.compile(rb"^void sub_A08264A0\(void\) \{", re.M)
FORBIDDEN_STATUS_PREFIXES = ("generated/", "build/")


class FakeBuilder:
    ROOT, GENERATED, OUT, RENDER_GEN = Path("/orig"), Path("/orig/generated"), Path("/orig/out"), Path("/orig/out/gen")

    def __init__(self, fail=False):
        self.seen_roots, self.fail = [], fail

    def generated_sources(self):
        return [Path("/main/generated/a.c"), Path("/main/generated/b.c")]

    def override_source(self, origin, local_xmm):
        self.seen_roots.append((self.ROOT, self.GENERATED, self.OUT, self.RENDER_GEN, local_xmm))
        if self.fail:
            raise ValueError("boom")
        return (Path("/patched/a.c"), ["-Iandroid/host"]) if origin.name == "a.c" else (origin, [])

    def resource_enumeration_source(self, local_xmm):
        return Path("/out/native-generated/enum.c")


class PatchedSourcesTests(unittest.TestCase):
    def run_patched(self, builder):
        return tool.patched_sources(builder, Path("/main"), Path("/work/build/switch"))

    def test_override_sees_main_root_and_result_keeps_order(self):
        builder = FakeBuilder()
        result = self.run_patched(builder)
        self.assertEqual(builder.seen_roots[0], (Path("/main"), Path("/main/generated"),
                                                 Path("/work/build/switch"), Path("/work/build/switch/gen"), True))
        self.assertEqual([entry[0].name for entry in result], ["a.c", "b.c", "enum.c"])
        self.assertEqual(result[0], (Path("/main/generated/a.c"), Path("/patched/a.c"), ["-Iandroid/host"]))
        self.assertEqual(result[1], (Path("/main/generated/b.c"),) * 2 + ([],))

    def test_native_enumeration_is_appended_without_flags(self):
        origin, source, flags = self.run_patched(FakeBuilder())[-1]
        self.assertEqual((origin, source, flags), (Path("/out/native-generated/enum.c"),) * 2 + ([],))

    def test_globals_restored_after_success_and_after_error(self):
        builder = FakeBuilder()
        before = (builder.ROOT, builder.GENERATED, builder.OUT, builder.RENDER_GEN)
        self.run_patched(builder)
        self.assertEqual((builder.ROOT, builder.GENERATED, builder.OUT, builder.RENDER_GEN), before)
        failing = FakeBuilder(fail=True)
        with self.assertRaises(ValueError):
            self.run_patched(failing)
        self.assertEqual((failing.ROOT, failing.GENERATED, failing.OUT, failing.RENDER_GEN), before)


class FlagAndSelectionTests(unittest.TestCase):
    def test_relative_include_flags_become_container_absolute(self):
        self.assertEqual(tool.container_flag("-Igenerated/sims2-x86"), "-I/src/generated/sims2-x86")
        self.assertEqual(tool.container_flag("-Iandroid/host"), "-I/src/android/host")
        self.assertEqual(tool.container_flag("-I/abs/path"), "-I/abs/path")
        self.assertEqual(tool.container_flag("-DX=1"), "-DX=1")

    def test_only_filters_by_origin_and_fails_without_match(self):
        entries = [(Path("/g/a.c"), 1, []), (Path("/g/b.c"), 2, [])]
        self.assertEqual(tool.select_only(entries, "b.c"), [entries[1]])
        with self.assertRaises(SystemExit):
            tool.select_only(entries, "zzz")

    def test_raw_is_default_variant(self):
        self.assertEqual(tool.parse_arguments([]).variant, "raw")
        self.assertEqual(tool.parse_arguments(["--variant", "patched", "--only", "x"]).only, "x")


def docker_unavailable_reason():
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", switch_toolchain.DEFAULT_CONTEXT)
    try:
        switch_toolchain.require_docker(context)
    except SystemExit as error:
        return str(error)
    if not (tool.default_generated_dir() / "sims2-x86").is_dir():
        return "generated directory %s missing" % tool.default_generated_dir()
    return ""


def defining_file():
    for path in sorted((tool.default_generated_dir() / "sims2-x86").glob("*.c")):
        if DEFINITION.search(path.read_bytes()):
            return path
    raise SystemExit("no generated file defines void %s(void)" % OVERRIDDEN_SYMBOL)


def object_symbols(object_path):
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", switch_toolchain.DEFAULT_CONTEXT)
    prefix = tool.docker_prefix(context, tool.DEFAULT_IMAGE, tool.default_generated_dir(), tool.PATCHED_OUT)
    nm = subprocess.run(prefix + ["aarch64-none-elf-nm", "%s/obj/%s" % (tool.CONTAINER_OUT, object_path.name)],
                        capture_output=True, text=True)
    if nm.returncode != 0:
        raise SystemExit("nm failed: " + nm.stderr.strip())
    return [line.split() for line in nm.stdout.splitlines() if len(line.split()) == 3]


def compile_one_patched_file():
    source = defining_file()
    done = subprocess.run([sys.executable, str(TOOLS / "build_switch_generated.py"), "--variant", "patched",
                           "--only", source.name, "--jobs", "1"], cwd=ROOT)
    if done.returncode != 0:
        print("FAIL patched one-file compile of %s (exit %d)" % (source.name, done.returncode))
        return None
    return tool.PATCHED_OUT / "obj" / (source.stem + ".o")


def check_native_override(object_path):
    defined = {name: kind for _, kind, name in object_symbols(object_path)}
    if defined.get(OVERRIDDEN_SYMBOL + "_lifted") != "T":
        print("FAIL %s_lifted is not defined as T" % OVERRIDDEN_SYMBOL)
        return 1
    if OVERRIDDEN_SYMBOL in defined and defined[OVERRIDDEN_SYMBOL] != "U":
        print("FAIL %s is still defined in generated code" % OVERRIDDEN_SYMBOL)
        return 1
    print("PASS %s_lifted defined, %s not defined by generated code" % (OVERRIDDEN_SYMBOL, OVERRIDDEN_SYMBOL))
    return 0


def check_tree_clean():
    lines = subprocess.run(["git", "status", "--short"], cwd=ROOT, capture_output=True, text=True).stdout
    dirty = [line for line in lines.splitlines() if line[3:].startswith(FORBIDDEN_STATUS_PREFIXES)]
    if dirty:
        print("FAIL git status lists generated/ or build/ paths: %s" % dirty)
        return 1
    print("PASS git status shows nothing under generated/ or build/")
    return 0


ADR = ROOT / "docs/adr/0004-switch-m3-host-runtime-facts.md"
ADR_KEYS = ("command", "wall time", "peak RSS", "object count", "patched files", "native override")
EXPECTED_OBJECTS = 446  # 445 generated sources plus the native resource enumeration


def adr_generated_section():
    text = ADR.read_text()
    match = re.search(r"^## Generated build\n(.*?)(?=^## )", text, re.M | re.S)
    return match.group(1) if match else ""


def check_full_build_record():
    objects = sorted((tool.PATCHED_OUT / "obj").glob("*.o"))
    section = adr_generated_section()
    missing = [key for key in ADR_KEYS if ("`%s`" % key) not in section]
    if len(objects) != EXPECTED_OBJECTS or missing:
        print("FAIL full patched build: %d objects (want %d), ADR keys missing: %s"
              % (len(objects), EXPECTED_OBJECTS, missing))
        return 1
    print("PASS %d patched objects and ADR 'Generated build' keys present" % len(objects))
    return 0


def docker_part():
    reason = docker_unavailable_reason()
    if reason:
        print("SKIPPED docker patched compile: " + reason)
        return 0
    object_path = compile_one_patched_file()
    if object_path is None:
        return 1
    return check_native_override(object_path) | check_tree_clean()


def main():
    suite = unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__])
    if not unittest.TextTestRunner(verbosity=1).run(suite).wasSuccessful():
        return 1
    return docker_part() | check_full_build_record()


if __name__ == "__main__":
    sys.exit(main())
