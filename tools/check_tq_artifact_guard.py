#!/usr/bin/env python3
"""Host unit tests for stale-output guard in tools/tq_parsers.py (TDD)."""
from __future__ import annotations

import os
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tq_parsers  # noqa: E402


class TqArtifactGuardTest(unittest.TestCase):
    def test_stale_nro_fails_with_stale_output(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            nro = Path(tmp) / "sims2_m3.nro"
            nro.write_bytes(b"NRO0")
            now = time.time()
            os.utime(nro, (now - 120, now - 120))
            out = tq_parsers.parse_build_nro(
                {"args": {}}, 0, [], {"nro": str(nro), "nro_display": "sims2_m3.nro", "start_ts": now}
            )
            self.assertEqual(out.verdict, "fail")
            self.assertEqual(out.reason, "stale-output")

    def test_tq_execute_classify_injects_start_ts_for_build_nro(self) -> None:
        import tq_execute
        import tq_kinds
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "sims2.nro"
            nro.write_bytes(b"NRO0")
            log_path = tmp_path / "job.log"
            log_path.write_text("", encoding="utf-8")
            now = time.time()
            os.utime(nro, (now - 120, now - 120))
            inv = tq_kinds.Invocation(["true"], {"nro": str(nro), "nro_display": "sims2.nro"})
            run = type("Run", (), {"reason": "ok", "exit_code": 0})()
            out_stale = tq_execute.classify({"kind": "build_nro", "args": {}}, run, inv, log_path, start_ts=now)
            self.assertEqual(out_stale.verdict, "fail")
            self.assertEqual(out_stale.reason, "stale-output")

            os.utime(nro, (now + 1, now + 1))
            out_ok = tq_execute.classify({"kind": "build_nro", "args": {}}, run, inv, log_path, start_ts=now)
            self.assertEqual(out_ok.verdict, "pass")

    def test_fresh_nro_passes_with_mtime_and_sha256(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            nro = Path(tmp) / "sims2_m3.nro"
            nro.write_bytes(b"NRO0")
            now = time.time()
            os.utime(nro, (now + 1, now + 1))
            out = tq_parsers.parse_build_nro(
                {"args": {}}, 0, [], {"nro": str(nro), "nro_display": "sims2_m3.nro", "start_ts": now}
            )
            self.assertEqual(out.verdict, "pass")
            self.assertEqual(out.reason, "ok")
            self.assertIn("mtime", out.summary)
            self.assertIn("sha256", out.summary)

    def test_stale_build_generated_report_fails_with_stale_output(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            rep = Path(tmp) / "undefined.txt"
            rep.write_text("", encoding="utf-8")
            now = time.time()
            os.utime(rep, (now - 120, now - 120))
            out = tq_parsers.parse_build_generated(
                {"args": {}}, 0, [], {"undefined_report": str(rep), "start_ts": now}
            )
            self.assertEqual(out.verdict, "fail")
            self.assertEqual(out.reason, "stale-output")

    def test_tq_execute_classify_injects_start_ts_for_build_nro(self) -> None:
        import tq_execute
        import tq_kinds
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "sims2.nro"
            nro.write_bytes(b"NRO0")
            log_path = tmp_path / "job.log"
            log_path.write_text("", encoding="utf-8")
            now = time.time()
            os.utime(nro, (now - 120, now - 120))
            inv = tq_kinds.Invocation(["true"], {"nro": str(nro), "nro_display": "sims2.nro"})
            run = type("Run", (), {"reason": "ok", "exit_code": 0})()
            out_stale = tq_execute.classify({"kind": "build_nro", "args": {}}, run, inv, log_path, start_ts=now)
            self.assertEqual(out_stale.verdict, "fail")
            self.assertEqual(out_stale.reason, "stale-output")

            os.utime(nro, (now + 1, now + 1))
            out_ok = tq_execute.classify({"kind": "build_nro", "args": {}}, run, inv, log_path, start_ts=now)
            self.assertEqual(out_ok.verdict, "pass")


if __name__ == "__main__":
    unittest.main()
