"""Tests for tools/emulator_log_triage.py (RED first: the module did not exist)."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import emulator_log_triage as triage  # noqa: E402

PREFIX = "00:00:10.000 |%s| %s "
DEBUG = PREFIX % ("W", "HLE.GuestThread.48 KernelSvc") + "OutputDebugString: "


def line(level: str, source: str, text: str) -> str:
    return PREFIX % (level, source) + text


class ClassifyTest(unittest.TestCase):
    def test_known_environment_lines_carry_their_id(self) -> None:
        cases = {
            "ENV-NPDM": line("W", "Loader GetNpdm:", "NPDM file not found, using default values!"),
            "ENV-TIMEZONE": line("E", "ServiceTime InitializeLocationNameCache:", "TimeZoneBinary system title not found! x"),
            "ENV-SDL-AUDIO-INFO": line("E", "Application .ctor:", 'SDL_GetDefaultAudioInfo failed with error "That operation is not supported"'),
            "ENV-STUB": line("S", "HLE.OsThread.47 ServiceAm", "GetAppletResourceUserId: Stubbed. {a: 1}"),
            "ENV-HID": line("W", "GUI.WindowThread Hid", "Remap: No matching controllers found. Application requests 'ProController' on 'Player1, Handheld'"),
        }
        for expected, text in cases.items():
            self.assertEqual(triage.classify(text).identifier, expected)

    def test_known_open_items_point_to_the_todo_row(self) -> None:
        shader = DEBUG + "SIMS2_LOG [s2r] shader library sdmc:/x/s2r_shaderlib.bin is missing: every shader is translated on the device"
        jit = line("W", "HLE.GuestThread.48 Cpu", "Allocate: JIT Cache Region 3 exhausted, creating new Cache Region 4 (2 GB Total Allocation).")
        linkers = DEBUG + "SIMS2_LOG [s2r-gl] programs link on the render thread (debug.s2.asynclink=0)"
        self.assertIsNone(triage.classify(linkers))      # the default state is not an error line any more
        failed = DEBUG + "SIMS2_LOG [s2r-gl] linker context 0 failed (EGL error 0x3003)"
        self.assertEqual(triage.classify(failed).identifier, "E4")
        self.assertEqual(triage.classify(shader).identifier, "E3")
        self.assertEqual(triage.classify(jit).identifier, "E5")

    def test_unknown_error_and_warning_lines_are_reported(self) -> None:
        self.assertEqual(triage.classify(line("E", "Gpu Foo:", "something broke")).identifier, triage.UNKNOWN)
        self.assertEqual(triage.classify(DEBUG + "SIMS2_LOG [files] write-back of x at 0 failed: Bad file number").identifier, triage.UNKNOWN)

    def test_ams_guard_regression_is_never_benign(self) -> None:
        text = line("W", "HLE.GuestThread.48 KernelSvc", ": SendSyncRequest() = InvalidCurrentMemory")
        self.assertEqual(triage.classify(text).identifier, triage.UNKNOWN)

    def test_periodic_and_info_lines_are_ignored(self) -> None:
        for text in (DEBUG + "SIMS2_SWITCH_HEARTBEAT 7", DEBUG + "SIMS2_LOG [iostat] 2.0 s main cpu 2.00 | fail 0",
                     DEBUG + "SIMS2_SWITCH_INI source=file read=ok content=ok unknown=0 invalid=0 duplicates=0",
                     line("I", "Configuration LogValueChange:", "AudioBackend set to: Dummy")):
            self.assertIsNone(triage.classify(text))


class SummaryTest(unittest.TestCase):
    def test_a_log_with_only_known_lines_is_clean(self) -> None:
        lines = ["junk", "--- emulator output ---", line("W", "Loader GetNpdm:", "NPDM file not found, using default values!")]
        report = triage.triage(lines)
        self.assertTrue(report.clean)
        self.assertEqual(report.counts["ENV-NPDM"], 1)

    def test_only_the_complete_part_of_a_job_log_is_read(self) -> None:
        lines = [line("E", "Gpu A:", "only in the first part"), "--- emulator output ---", line("E", "Gpu B:", "x"),
                 "=== SDMC ls BEGIN ===", line("E", "Gpu C:", "dump")]
        self.assertEqual(len(triage.triage(lines).unknown), 1)


if __name__ == "__main__":
    unittest.main()
