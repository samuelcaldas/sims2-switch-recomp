#!/usr/bin/env python3
"""Host test for tools/switch_crash_report.py and tools/switch_exception_decode.py (synthetic report and map).

Purpose: pin how an Atmosphere crash report is parsed and symbolized, how a break that comes from libnx's exception
return path is recognised, and how the SIMS2_SWITCH_EXCEPTION line (esr, far, pc) is decoded.
Inputs: none (the report and the link map are written to a temporary directory; no game or key data).
Environment: none. Output: unittest result on stdout; the report written by the CLI test goes to a temporary directory.
Example: python3 tools/check_switch_crash_report.py
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import switch_crash_report as crash_report  # noqa: E402
import switch_exception_decode as decode  # noqa: E402
import switch_symbolize as symbolize  # noqa: E402

BASE = 0x48FC78B000
MODULE_END = 0x4904AEB000
LINE = "    %-28s %s\n"
MAP_TEXT = """\
Memory Configuration

.text           0x0000000000000000  0x8400000
 .text          0x000000000049db00      0x400 sims2.o
                0x000000000049db00                sub_A005F77F
 .text          0x000000000832cf10       0x20 libnx.a(svc.o)
                0x000000000832cf10                svcBreak
 .text          0x00000000083319d0       0x40 libnx.a(exception.o)
                0x00000000083319d0                __libnx_exception_returnentry
.rodata         0x0000000008400000   0x100
"""


def address_line(label, value, offset=None):
    suffix = "" if offset is None else " (sims2_m3 + 0x%x)" % offset
    return LINE % (label + ":", "%016x%s" % (value, suffix))


def registers(pc_offset, lr_offset):
    return (address_line("FP", 0x9D843FD30) + address_line("LR", BASE + lr_offset, lr_offset) +
            address_line("SP", 0x4906266F50) + address_line("PC", BASE + pc_offset, pc_offset))


def trace(offsets, outside=()):
    """Stack Trace rows: frames inside the module (with the (module + offset) suffix), then raw addresses."""
    rows = [address_line("ReturnAddress[%02d]" % index, BASE + off, off) for index, off in enumerate(offsets)]
    rows += [address_line("ReturnAddress[%02d]" % (len(offsets) + index), raw) for index, raw in enumerate(outside)]
    return "    Stack Trace:\n" + "".join(rows)


def report_text(break_pc=0x832CF14, break_lr=0x83319E4):
    crashed = ("    Thread ID:                   0000000000000518\n    Registers:\n" + registers(break_pc, break_lr) +
               trace([0x49DE0C], outside=(0x50000000001,)))
    other = ("    Thread ID:                   00000000000004f2\n"
             "    Stack Region:                00000009ecc0a000-00000009ecd0a000\n    Registers:\n" +
             registers(0x832CF18, 0x49DE20) + trace([0x49DE0C]))
    return ("Atmosphère Crash Report (v1.7):\nResult:                          0xCA8 (2168-0006)\n\n"
            "Process Info:\n    Process Name:                hbloader\n    Program ID:                  010089a0197e4000\n"
            "Exception Info:\n    Type:                        User Break\n"
            "    Address:                     %016x (sims2_m3 + 0x%x)\n    Break Reason:                0x0\n" %
            (BASE + break_pc + 4, break_pc + 4) +
            "Crashed Thread Info:\n" + crashed + "    TLS Address:                 000000297a55c600\n"
            "Module Info:\n    Number of Modules:           01\n    Module 00:\n"
            "        Address:                 %016x-%016x\n        Name:                    sims2_m3\n" %
            (BASE, MODULE_END) +
            "Thread Report:\nNumber of Threads:               2\nThreads[00]:\n" + other +
            "Threads[01]:\n" + crashed)


class ReportFixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.map_path = Path(self.tmp.name) / "sims2_m3.map"
        self.map_path.write_text(MAP_TEXT, encoding="utf-8")
        self.symbols = symbolize.load_symbol_table(self.map_path)

    def render(self, text=None, facts=None):
        return crash_report.render(crash_report.parse_report(text or report_text()), self.symbols, facts)


class ParseTest(ReportFixture):
    def test_the_header_the_module_and_the_crashed_thread_are_read(self):
        report = crash_report.parse_report(report_text())
        self.assertEqual(report.result, "0xCA8 (2168-0006)")
        self.assertEqual(report.exception_type, "User Break")
        self.assertEqual((report.module_name, report.module_base, report.module_end), ("sims2_m3", BASE, MODULE_END))
        self.assertEqual(report.crashed.thread_id, "0000000000000518")
        self.assertEqual(report.crashed.registers["PC"], BASE + 0x832CF14)

    def test_every_thread_of_the_report_is_listed_with_its_frames(self):
        report = crash_report.parse_report(report_text())
        self.assertEqual([thread.thread_id for thread in report.threads], ["00000000000004f2", "0000000000000518"])
        self.assertEqual(len(report.crashed.frames), 2)

    def test_a_text_that_is_not_a_crash_report_is_refused(self):
        with self.assertRaises(crash_report.NotACrashReport):
            crash_report.parse_report("hello\n")


class RenderTest(ReportFixture):
    def test_the_break_site_and_the_frames_get_their_function_names(self):
        text = self.render()
        self.assertIn("svcBreak+0x4", text)
        self.assertIn("__libnx_exception_returnentry+0x14", text)
        self.assertIn("sub_A005F77F+0x30c", text)

    def test_a_break_from_the_exception_return_path_points_at_the_exception_line(self):
        self.assertIn("SIMS2_SWITCH_EXCEPTION", self.render())

    def test_an_address_outside_the_module_is_marked_not_symbolized(self):
        self.assertIn("outside sims2_m3", self.render())

    def test_a_break_that_is_not_in_svcbreak_warns_that_the_map_may_not_match(self):
        text = self.render(report_text(break_pc=0x49DE10, break_lr=0x49DE20))
        self.assertIn("map may not match this build", text)

    def test_the_other_threads_are_listed_and_the_crashed_one_is_flagged(self):
        text = self.render()
        self.assertIn("00000000000004f2", text)
        self.assertIn("<- crashed", text)


class CommandLineTest(ReportFixture):
    def test_the_report_is_written_to_a_file_and_its_path_is_printed(self):
        report = Path(self.tmp.name) / "01796844055_crash.log"
        report.write_text(report_text(), encoding="utf-8")
        out = Path(self.tmp.name) / "out" / "result.md"
        proc = subprocess.run([sys.executable, str(TOOLS / "switch_crash_report.py"), str(report), "--map",
                               str(self.map_path), "--out", str(out)], capture_output=True, text=True)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("svcBreak+0x4", out.read_text(encoding="utf-8"))
        self.assertEqual(proc.stdout.strip().splitlines()[-1], "report: %s" % out)

    def test_a_missing_map_is_an_error_before_any_work(self):
        report = Path(self.tmp.name) / "crash.log"
        report.write_text(report_text(), encoding="utf-8")
        proc = subprocess.run([sys.executable, str(TOOLS / "switch_crash_report.py"), str(report), "--map",
                               str(Path(self.tmp.name) / "missing.map")], capture_output=True, text=True)
        self.assertEqual(proc.returncode, 2)
        self.assertIn("missing.map", proc.stderr)


class ExceptionLineTest(ReportFixture):
    FIELDS = ("desc=0x101 esr=0x96000045 pc=0x%x far=0x2a00123456 guest=0x00123456 lr=0x%x sp=0x4906266f50 "
              "fp=0x9d843fd30 base=0x%x" % (BASE + 0x49DE0C, BASE + 0x832CF14, BASE))

    def test_the_fields_are_read_from_a_log_line(self):
        facts = decode.parse_exception_line("t SIMS2_SWITCH_EXCEPTION " + self.FIELDS)
        self.assertEqual(facts["esr"], 0x96000045)
        self.assertEqual(facts["guest"], 0x123456)

    def test_guest_none_is_kept_as_none(self):
        facts = decode.parse_exception_line("SIMS2_SWITCH_EXCEPTION desc=0x101 guest=none far=0x8")
        self.assertIsNone(facts["guest"])

    def test_a_write_to_an_unmapped_guest_page_is_named_with_the_guest_address(self):
        lines = "\n".join(decode.decode(decode.parse_exception_line("SIMS2_SWITCH_EXCEPTION " + self.FIELDS),
                                        self.symbols.name))
        self.assertIn("data abort", lines)
        self.assertIn("write", lines)
        self.assertIn("translation fault, level 1", lines)
        self.assertIn("guest address 0x00123456", lines)
        self.assertIn("sub_A005F77F+0x30c", lines)

    def test_syndrome_classes_that_the_game_can_raise(self):
        self.assertEqual(decode.describe_syndrome(0x92000021), "data abort (lower EL), read, alignment fault")
        self.assertEqual(decode.describe_syndrome(0x9200004F), "data abort (lower EL), write, permission fault, level 3")
        self.assertEqual(decode.describe_syndrome(0x82000007), "instruction abort (lower EL), translation fault, level 3")

    def test_the_report_carries_the_decoded_exception_when_a_line_is_given(self):
        facts = decode.parse_exception_line("SIMS2_SWITCH_EXCEPTION " + self.FIELDS)
        self.assertIn("guest address 0x00123456", self.render(facts=facts))

    def test_a_line_from_another_run_is_flagged_by_its_module_base(self):
        facts = decode.parse_exception_line("SIMS2_SWITCH_EXCEPTION " + self.FIELDS.replace(hex(BASE)[2:], "1000"))
        self.assertIn("another run", self.render(facts=facts))


class StackRemarkTest(ReportFixture):
    """The report of E17 could not place the faulting stack pointer; the exception line carries sp and far."""
    STACK_POINTER = 0x9D843FD30
    FIELDS = "desc=0x101 esr=0x%x pc=0x%x far=0x%x guest=none lr=0x%x sp=0x9d843fd30 fp=0x9d843fd30 base=0x%x"

    def decoded(self, esr, far):
        line = "SIMS2_SWITCH_EXCEPTION " + self.FIELDS % (esr, BASE + 0x49DE0C, far, BASE + 0x832CF14, BASE)
        return "\n".join(decode.decode(decode.parse_exception_line(line), self.symbols.name))

    def test_a_translation_fault_just_below_sp_is_a_stack_overflow_suspect(self):
        lines = self.decoded(0x96000045, self.STACK_POINTER - 4096)
        self.assertIn("4096 bytes below sp", lines)
        self.assertIn("stack overflow suspected", lines)

    def test_an_alignment_fault_next_to_sp_is_a_stack_access_but_not_an_overflow(self):
        lines = self.decoded(0x96000021, self.STACK_POINTER + 8)
        self.assertIn("8 bytes above sp", lines)
        self.assertNotIn("stack overflow", lines)

    def test_a_fault_exactly_at_sp_is_next_to_it(self):
        self.assertIn("0 bytes above sp", self.decoded(0x96000045, self.STACK_POINTER))

    def test_the_window_edge_counts_and_one_byte_more_does_not(self):
        self.assertIn("bytes below sp", self.decoded(0x96000045, self.STACK_POINTER - decode.STACK_WINDOW))
        self.assertNotIn("sp", self.decoded(0x96000045, self.STACK_POINTER - decode.STACK_WINDOW - 1))

    def test_a_fault_far_from_sp_gets_no_stack_remark(self):
        self.assertNotIn("stack", self.decoded(0x96000045, 0x2A00123456))

    def test_a_line_without_sp_gets_no_stack_remark(self):
        facts = decode.parse_exception_line("SIMS2_SWITCH_EXCEPTION desc=0x101 esr=0x96000045 far=0x1000")
        self.assertNotIn("stack", "\n".join(decode.decode(facts, self.symbols.name)))


if __name__ == "__main__":
    unittest.main()
