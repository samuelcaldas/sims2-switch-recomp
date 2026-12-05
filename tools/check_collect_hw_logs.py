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
                "SIMS2_SWITCH_ENV=console\n"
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
            self.assertIn("SIMS2_SWITCH_ENV=console", proc.stdout)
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


if __name__ == "__main__":
    unittest.main()
