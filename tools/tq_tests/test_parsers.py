from support import unittest
from tq_parsers import parse_build_runtime, parse_check_all, parse_emulator_log

CHECK_ALL = """check_guest_mem.py        PASS     guest_mem OK
check_switch_nro.py       SKIPPED  needs Docker: docker context 'docker-dev' is not usable: x
check_platform_guards.py  FAIL     bad line one | bad line two
passed=1 failed=1 skipped=1
"""

EMULATOR = """boot
OutputDebugString: SIMS2_SWITCH_BOOT_OK
SIMS2_SWITCH_HOST_STAGE alpha
SIMS2_SWITCH_IMPORT kernel32!Foo
SIMS2_SWITCH_IMPORT kernel32!Bar
SIMS2_SWITCH_TRACE pt detail
SIMS2_SWITCH_PROGRESS point=x count=3
SIMS2_SWITCH_HEARTBEAT 1
OutputDebugString: SIMS2_SWITCH_HEARTBEAT 2
SIMS2_SWITCH_GLES_FRAME_OK 0xdeadbeef
SIMS2_SWITCH_STOP fatal oops
unrelated
"""


class CheckAllParserTest(unittest.TestCase):
    def test_table_and_counts(self):
        summary = parse_check_all(CHECK_ALL.splitlines())
        self.assertEqual([row["name"] for row in summary["checks"]],
                         ["check_guest_mem.py", "check_switch_nro.py", "check_platform_guards.py"])
        self.assertEqual(summary["counts"], {"passed": 1, "failed": 1, "skipped": 1})
        self.assertEqual(summary["red"], ["check_platform_guards.py"])
        self.assertTrue(summary["matched"])

    def test_unmatched_output_is_reported_not_guessed(self):
        summary = parse_check_all(["garbage", "more"])
        self.assertFalse(summary["matched"])
        self.assertEqual(summary["checks"], [])


class EmulatorParserTest(unittest.TestCase):
    def test_digest(self):
        digest = parse_emulator_log(EMULATOR.splitlines())
        self.assertEqual(digest["first"], "SIMS2_SWITCH_BOOT_OK")
        self.assertEqual(digest["stop"], "SIMS2_SWITCH_STOP fatal oops")
        self.assertEqual(digest["last_import"], "SIMS2_SWITCH_IMPORT kernel32!Bar")
        self.assertEqual(digest["last_host_stage"], "SIMS2_SWITCH_HOST_STAGE alpha")
        self.assertEqual(digest["last_trace"], "SIMS2_SWITCH_TRACE pt detail")
        self.assertEqual(digest["last_progress"], "SIMS2_SWITCH_PROGRESS point=x count=3")
        self.assertEqual(digest["heartbeats"], 2)
        self.assertEqual(digest["tag_counts"]["IMPORT"], 2)
        self.assertEqual(digest["checksums"], ["SIMS2_SWITCH_GLES_FRAME_OK 0xdeadbeef"])
        self.assertLess(len(str(digest)), 2000)

    def test_empty_log(self):
        digest = parse_emulator_log([])
        self.assertIsNone(digest["first"])
        self.assertEqual(digest["heartbeats"], 0)

    def test_present_digest_preserves_last_frame(self):
        lines = ["SIMS2_SWITCH_PRESENT frame=2", "SIMS2_SWITCH_PRESENT frame=120"]
        digest = parse_emulator_log(lines)
        self.assertEqual(digest["last_present"], "SIMS2_SWITCH_PRESENT frame=120")
        self.assertEqual(digest["presents"], lines)

    def test_frame_stats_visible_in_summary(self):
        lines = ["SIMS2_SWITCH_FRAME_STATS frame=%d nonblack=%d" % (frame, index)
                 for index, frame in enumerate((30, 120, 600, 1800, 3600), 1)]
        self.assertEqual(parse_emulator_log(lines)["frame_stats"], lines)


class BuildRuntimeParserTest(unittest.TestCase):
    def test_compile_errors_fail_even_when_tool_exit_is_zero(self):
        job = {"args": {"target": "compile"}}
        lines = ["mojoshader patch applied: False; files 92, pass 91, fail 1"]
        result = parse_build_runtime(job, 0, lines, {})
        self.assertEqual((result.verdict, result.reason), ("fail", "compile-errors"))
        self.assertEqual(result.summary["failed"], 1)

    def test_clean_compile_passes_without_an_nro(self):
        job = {"args": {"target": "compile"}}
        lines = ["mojoshader patch applied: False; files 92, pass 92, fail 0"]
        result = parse_build_runtime(job, 0, lines, {})
        self.assertEqual((result.verdict, result.reason), ("pass", "compile-clean"))


if __name__ == "__main__":
    unittest.main()
