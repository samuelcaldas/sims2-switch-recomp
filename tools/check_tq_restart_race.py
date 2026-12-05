#!/usr/bin/env python3
"""Host unit tests for orphaned running-job recovery and locked ensure_daemon restart (TDD)."""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tq_context  # noqa: E402
import tq_daemon  # noqa: E402
import tq_store  # noqa: E402


class TqRestartRaceTest(unittest.TestCase):
    def test_recover_orphaned_running_job_marks_failed_daemon_restart(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            store = tq_store.Store(tmp_path / "queue")
            ctx = tq_context.Context(store, tmp_path, {})
            job = {"id": "job-orphan", "kind": "check", "state": "running", "submitted_epoch": 1.0}
            store.save_job(job)

            tq_daemon.recover_orphaned_jobs(ctx)
            loaded = store.load_job("job-orphan")
            self.assertEqual(loaded["state"], "done")
            self.assertEqual(loaded["verdict"], "fail")
            self.assertEqual(loaded["reason"], "daemon-restart")


if __name__ == "__main__":
    unittest.main()
