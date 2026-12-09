#!/usr/bin/env python3
"""Host unit test for tools/collect_hw_logs.py with a fake SD directory (TDD)."""
from __future__ import annotations

import hashlib
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "collect_hw_logs.py"


class CollectHwLogsTest(unittest.TestCase):
    def test_collects_logs_and_nro_sha256_from_fake_sd(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            sd = tmp_path / "sd"
            sims2 = sd / "switch" / "sims2"
            sims2.mkdir(parents=True)
            (sims2 / "sims2-log.txt").write_text(
                "SIMS2_SWITCH_BUILD sha=abc dirty=0 built=2026-12-05T00:00:00Z kind=m3\n"
                "SIMS2_SWITCH_MEM total=100 used=20 limit=200 cur=30\n"
                "SVC_FAIL mprotect ENOMEM\n"
                "SIMS2_SWITCH_STOP reason=guest-exit\n",
                encoding="utf-8",
            )
            (sims2 / "sims2-log.prev.txt").write_text("prev\n", encoding="utf-8")
            (sims2 / "sims2.log").write_text("log\n", encoding="utf-8")
            nro_bytes = b"NRO0_FAKE"
            (sims2 / "sims2_m3.nro").write_bytes(nro_bytes)
            out_dir = tmp_path / "out" / "hw-run-test"

            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--sd", str(sd), "--out", str(out_dir)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertTrue((out_dir / "sims2-log.txt").is_file())
            self.assertTrue((out_dir / "sims2-log.prev.txt").is_file())
            self.assertTrue((out_dir / "sims2.log").is_file())
            sha_txt = (out_dir / "nro.sha256").read_text(encoding="utf-8")
            self.assertIn(hashlib.sha256(nro_bytes).hexdigest(), sha_txt)
            self.assertIn("SIMS2_SWITCH_BUILD sha=abc", proc.stdout)
            self.assertNotIn("ENV:", proc.stdout)
            self.assertIn("SIMS2_SWITCH_MEM total=100", proc.stdout)
            self.assertIn("SVC_FAIL mprotect ENOMEM", proc.stdout)
            self.assertIn("SIMS2_SWITCH_STOP reason=guest-exit", proc.stdout)

    def test_prints_cm_probe_summary_when_present(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            sd = tmp_path / "sd"
            sims2 = sd / "switch" / "sims2"
            sims2.mkdir(parents=True)
            (sims2 / "sims2-log.txt").write_text(
                "SIMS2_SWITCH_BUILD sha=abc dirty=0 built=2026-12-05T00:00:00Z kind=m3\n"
                "SIMS2_CM_PROBE_2M count=10 result=0xce01\n"
                "SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01\n"
                "SIMS2_CM_PROBE_20M size=0x1400000 result=0x0\n"
                "SIMS2_CM_PROBE_64M size=0x4000000 result=0x0\n"
                "SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0xce01\n"
                "SIMS2_CM_PROBE_DONE\n",
                encoding="utf-8",
            )
            out_dir = tmp_path / "out" / "hw-run-cm"
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--sd", str(sd), "--out", str(out_dir)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn("CM_PROBE:", proc.stdout)
            self.assertIn("SIMS2_CM_PROBE_2M count=10 result=0xce01", proc.stdout)
            self.assertIn("SIMS2_CM_PROBE_MAP count=10 op=svcCreateCodeMemory result=0xce01", proc.stdout)
            self.assertIn("SIMS2_CM_PROBE_PARTIAL op=svcControlCodeMemory size=0xf000 result=0xce01", proc.stdout)

    def _run(self, sd: Path, out_dir: Path) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(SCRIPT), "--sd", str(sd), "--out", str(out_dir)],
            capture_output=True, text=True,
        )

    def _fake_sd(self, tmp_path: Path, log_text: str, report_names: tuple[str, ...] = (),
                 text_reports: tuple[str, ...] = ()) -> Path:
        sd = tmp_path / "sd"
        sims2 = sd / "switch" / "sims2"
        sims2.mkdir(parents=True)
        (sims2 / "sims2-log.txt").write_text(log_text, encoding="utf-8")
        reports = sd / "atmosphere" / "fatal_errors"
        reports.mkdir(parents=True)
        for name in report_names:
            (reports / name).write_bytes(b"AFE2")
        text_dir = sd / "atmosphere" / "fatal_reports"
        text_dir.mkdir(parents=True)
        for name in text_reports:
            (text_dir / name).write_text("Atmosphere Fatal Report\n", encoding="utf-8")
        return sd

    def test_reports_the_last_guard_line_and_dates_the_fatal_report_against_it(self) -> None:
        guard = (
            "SIMS2_SWITCH_IPC_GUARD tick=1000 bounced=1 bytes=10 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
            "SIMS2_SWITCH_IPC_GUARD tick=19200000 bounced=7 bytes=70 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        )
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp) / "out"
            sd = self._fake_sd(Path(tmp), guard, ("report_00000000036ee800.bin",))
            proc = self._run(sd, out_dir)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertTrue((out_dir / "atmosphere" / "fatal_errors" / "report_00000000036ee800.bin").is_file())
            self.assertIn("GUARD:   tick=19200000 (1.0 s since boot) bounced=7 bytes=70 refused=0", proc.stdout)
            self.assertIn("FATAL:   report_00000000036ee800.bin", proc.stdout)
            self.assertIn("(3.0 s since boot)", proc.stdout)
            self.assertIn("+2.0 s after the last GUARD line", proc.stdout)
            self.assertIn("READING: bounced>0 and a fatal report", proc.stdout)

    def test_reading_without_a_fatal_report_supports_the_cause_only_when_bounced(self) -> None:
        bounced = "SIMS2_SWITCH_IPC_GUARD tick=5 bounced=3 bytes=30 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        idle = "SIMS2_SWITCH_IPC_GUARD tick=5 bounced=0 bytes=0 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        with tempfile.TemporaryDirectory() as tmp:
            first = self._run(self._fake_sd(Path(tmp) / "a", bounced), Path(tmp) / "out-a")
            second = self._run(self._fake_sd(Path(tmp) / "b", idle), Path(tmp) / "out-b")
            self.assertIn("FATAL:   (none collected)", first.stdout)
            self.assertIn("READING: bounced>0, no fatal report of this boot: supports the cause", first.stdout)
            self.assertIn("READING: bounced=0, no fatal report of this boot: inconclusive", second.stdout)

    def test_reading_with_a_fatal_report_and_no_window_io_refutes_it_for_that_run(self) -> None:
        idle = "SIMS2_SWITCH_IPC_GUARD tick=5 bounced=0 bytes=0 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        with tempfile.TemporaryDirectory() as tmp:
            proc = self._run(self._fake_sd(Path(tmp), idle, ("report_0000000000000010.bin",)), Path(tmp) / "out")
            self.assertIn("READING: bounced=0 and a fatal report: died before any window I/O", proc.stdout)

    def test_a_report_older_than_the_last_guard_line_is_flagged_as_another_boot(self) -> None:
        late = "SIMS2_SWITCH_IPC_GUARD tick=1920000000 bounced=2 bytes=20 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        with tempfile.TemporaryDirectory() as tmp:
            proc = self._run(self._fake_sd(Path(tmp), late, ("report_0000000000000010.bin",)), Path(tmp) / "out")
            self.assertIn("likely another boot", proc.stdout)
            self.assertIn("READING: bounced>0, no fatal report of this boot: supports the cause", proc.stdout)
            self.assertIn("1 collected report ignored", proc.stdout)
            self.assertNotIn("the abort remains", proc.stdout)

    def test_a_text_report_without_a_tick_never_counts_for_the_reading(self) -> None:
        bounced = "SIMS2_SWITCH_IPC_GUARD tick=5 bounced=3 bytes=30 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        with tempfile.TemporaryDirectory() as tmp:
            sd = self._fake_sd(Path(tmp), bounced, text_reports=("01792958189_05f6641d153cc000.log",))
            proc = self._run(sd, Path(tmp) / "out")
            self.assertTrue((Path(tmp) / "out" / "atmosphere" / "fatal_reports" / "01792958189_05f6641d153cc000.log").is_file())
            self.assertIn("FATAL:   01792958189_05f6641d153cc000.log", proc.stdout)
            self.assertIn("READING: bounced>0, no fatal report of this boot: supports the cause", proc.stdout)
            self.assertIn("1 collected report ignored", proc.stdout)

    def test_a_late_report_beyond_ten_minutes_is_another_boot(self) -> None:
        bounced = "SIMS2_SWITCH_IPC_GUARD tick=5 bounced=3 bytes=30 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        with tempfile.TemporaryDirectory() as tmp:
            late = "report_0000000321162000.bin"   # 700 s after the last GUARD line (tick=5): beyond the 10 minute window
            proc = self._run(self._fake_sd(Path(tmp), bounced, (late,)), Path(tmp) / "out")
            self.assertIn("likely another boot", proc.stdout)
            self.assertIn("1 collected report ignored", proc.stdout)

    def test_collects_the_rolled_log_segments_and_reads_the_guard_across_them(self) -> None:
        guard = "SIMS2_SWITCH_IPC_GUARD tick=19200000 bounced=7 bytes=70 refused=0 first_cmd=0x0 first_addr=0x0 first_size=0x0\n"
        with tempfile.TemporaryDirectory() as tmp:
            out_dir = Path(tmp) / "out"
            sd = self._fake_sd(Path(tmp), "SIMS2_SWITCH_HEARTBEAT 9\n")
            sims2 = sd / "switch" / "sims2"
            (sims2 / "sims2-log.old.txt").write_text(guard, encoding="utf-8")
            (sims2 / "sims2-log.prev.old.txt").write_text("prev older segment\n", encoding="utf-8")
            proc = self._run(sd, out_dir)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertTrue((out_dir / "sims2-log.old.txt").is_file())
            self.assertTrue((out_dir / "sims2-log.prev.old.txt").is_file())
            self.assertIn("GUARD:   tick=19200000 (1.0 s since boot) bounced=7 bytes=70 refused=0", proc.stdout)

    def test_a_log_without_a_guard_line_says_so(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            proc = self._run(self._fake_sd(Path(tmp), "SIMS2_SWITCH_BUILD sha=abc dirty=0 built=x kind=m3\n"), Path(tmp) / "out")
            self.assertIn("GUARD:   (none: build without the guard, or [debug] log = false)", proc.stdout)
            self.assertIn("READING: no guard line: nothing to read", proc.stdout)


if __name__ == "__main__":
    unittest.main()
