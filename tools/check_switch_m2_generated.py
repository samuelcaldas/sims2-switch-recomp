#!/usr/bin/env python3
"""Task 8 check: pure helpers of build_switch_generated.py, its fail-fast guard, and a docker-dev
compile of the window exerciser plus a small sample of real generated files.

The docker part prints SKIPPED (never PASS) when docker or the generated directory is unavailable.
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

import build_switch_generated as tool  # noqa: E402
import switch_toolchain  # noqa: E402

REQUIRED_FLAGS = (
    "-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE",
    "-specs=/opt/devkitpro/libnx/switch.specs", "-D__SWITCH__", "-fno-strict-aliasing", "-fwrapv",
    "-fvisibility=hidden", "-ffp-contract=off", "-fno-math-errno", "-g0", "-ffunction-sections",
    "-w", "-O2", "-DRECOMP_GENERATED_CODE", "-DRECOMP_LOCAL_REGS", "-DRECOMP_PLAIN_MEMORY", "-DVOID_GUEST_BASE_RUNTIME",
    "-I/src/android/runtime", "-I/opt/devkitpro/libnx/include")
SAMPLE_COUNT = 4
UNDEFINED_REPORT = ROOT / "build/switch/gen/undefined-sample.txt"


class CacheKeyTests(unittest.TestCase):
    def test_same_input_same_key(self):
        self.assertEqual(tool.cache_key(b"a", "-O2", "gcc 15"), tool.cache_key(b"a", "-O2", "gcc 15"))

    def test_each_input_changes_key(self):
        base = tool.cache_key(b"a", "-O2", "gcc 15")
        self.assertNotEqual(base, tool.cache_key(b"a", "-O3", "gcc 15"))
        self.assertNotEqual(base, tool.cache_key(b"b", "-O2", "gcc 15"))
        self.assertNotEqual(base, tool.cache_key(b"a", "-O2", "gcc 16"))


class BuildCommandTests(unittest.TestCase):
    def test_contains_every_flag_source_and_c(self):
        command = tool.build_command("/src/x.c", tool.FLAGS)
        for flag in REQUIRED_FLAGS:
            self.assertIn(flag, command)
        self.assertIn("/src/x.c", command)
        self.assertIn("-c", command)


class VariantDefaultTests(unittest.TestCase):
    def test_default_variant_is_raw_and_cache_stays_in_gen(self):
        self.assertEqual(tool.parse_arguments([]).variant, "raw")
        self.assertEqual(tool.DEFAULT_OUT.name, "gen")
        self.assertIsNone(tool.parse_arguments([]).out)


class SelectSampleTests(unittest.TestCase):
    FIXTURE = ["a%d.c" % index for index in range(9)]

    def sized(self, paths):
        return {path: int(path[1:-2]) for path in paths}

    def test_three_is_smallest_median_largest(self):
        chosen = tool.select_sample(self.FIXTURE, 3, size_of=lambda p: int(p[1:-2]))
        self.assertEqual(chosen, ["a0.c", "a4.c", "a8.c"])

    def test_count_above_length_returns_all(self):
        chosen = tool.select_sample(self.FIXTURE[:2], 5, size_of=lambda p: int(p[1:-2]))
        self.assertEqual(sorted(chosen), self.FIXTURE[:2])

    def test_empty_raises(self):
        with self.assertRaises(ValueError):
            tool.select_sample([], 3, size_of=len)

    def test_four_is_deterministic_and_unique(self):
        first = tool.select_sample(self.FIXTURE, 4, size_of=lambda p: int(p[1:-2]))
        self.assertEqual(first, tool.select_sample(self.FIXTURE, 4, size_of=lambda p: int(p[1:-2])))
        self.assertEqual(len(set(first)), 4)
        self.assertTrue({"a0.c", "a4.c", "a8.c"} <= set(first))


class FailFastTests(unittest.TestCase):
    def run_tool(self, generated_dir):
        env = dict(os.environ, SIMS2_DOCKER_CONTEXT="no-such-context-for-test")
        return subprocess.run([sys.executable, str(TOOLS / "build_switch_generated.py"), "--sample", "1",
                               "--generated-dir", generated_dir], capture_output=True, text=True, env=env)

    def test_missing_directory_aborts_before_docker(self):
        result = self.run_tool("/nonexistent/generated-for-test")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated directory", result.stderr)
        self.assertNotIn("docker context", result.stderr)

    def test_empty_directory_aborts_before_docker(self):
        with tempfile.TemporaryDirectory() as empty:
            result = self.run_tool(empty)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("no .c files", result.stderr)
        self.assertNotIn("docker context", result.stderr)


def docker_unavailable_reason():
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", switch_toolchain.DEFAULT_CONTEXT)
    try:
        switch_toolchain.require_docker(context)
    except SystemExit as error:
        return str(error)
    if not (tool.default_generated_dir() / "sims2-x86").is_dir():
        return "generated directory %s missing" % tool.default_generated_dir()
    return ""


def docker_compile():
    reason = docker_unavailable_reason()
    if reason:
        print("SKIPPED docker compile: " + reason)
        return 0
    result = subprocess.run([sys.executable, str(TOOLS / "build_switch_generated.py"),
                             "--sample", str(SAMPLE_COUNT), "--with-exerciser", "--undefined-report",
                             str(UNDEFINED_REPORT)])
    if result.returncode != 0 or not UNDEFINED_REPORT.is_file():
        print("FAIL docker compile (exit %d)" % result.returncode)
        return 1
    print("PASS docker compile; nm -u report at %s" % UNDEFINED_REPORT)
    return 0


def main():
    suite = unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__])
    outcome = unittest.TextTestRunner(verbosity=1).run(suite)
    if not outcome.wasSuccessful():
        return 1
    return docker_compile()


if __name__ == "__main__":
    sys.exit(main())
