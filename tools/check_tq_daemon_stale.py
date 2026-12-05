#!/usr/bin/env python3
"""Host unit tests: modifying an imported tq*.py module marks the daemon stale (TDD)."""
from __future__ import annotations

import os
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tq_daemon_info  # noqa: E402


class DaemonStaleTest(unittest.TestCase):
    def test_newer_tq_module_marks_daemon_stale(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            tools_dir = tmp_path / "tools"
            tools_dir.mkdir()
            (tools_dir / "tq.py").write_text("# tq\n", encoding="utf-8")
            mod = tools_dir / "tq_execute.py"
            mod.write_text("# exec\n", encoding="utf-8")
            pid_file = tmp_path / "daemon.pid"
            pid_file.write_text("999999\n", encoding="utf-8")
            now = time.time()
            os.utime(tools_dir / "tq.py", (now - 60, now - 60))
            os.utime(pid_file, (now - 30, now - 30))
            os.utime(mod, (now, now))

            self.assertTrue(tq_daemon_info.modules_newer_than(tmp_path, pid_file))
            store = type("Store", (), {"root": tmp_path})()
            ctx = type("Ctx", (), {"main": tmp_path, "store": store})()
            state = tq_daemon_info.daemon_state(ctx, 999999)
            self.assertTrue(state["daemon_stale"])


if __name__ == "__main__":
    unittest.main()
