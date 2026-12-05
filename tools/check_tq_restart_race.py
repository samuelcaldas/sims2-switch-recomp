#!/usr/bin/env python3
"""Host unit tests for locked ensure_daemon and existing Worker.recover_orphans()."""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tq_context  # noqa: E402
import tq_store  # noqa: E402
import tq_worker  # noqa: E402


class TqRestartRaceTest(unittest.TestCase):
    def test_existing_worker_recover_orphans_marks_failed_worker_restarted(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            store = tq_store.Store(tmp_path / "queue")
            ctx = tq_context.Context(store, tmp_path, {})
            job = {"id": "job-orphan", "kind": "check", "state": "running", "submitted_epoch": 1.0, "worktree": str(tmp_path)}
            store.save_job(job)

            tq_worker.recover_orphans(ctx)
            loaded = store.load_job("job-orphan")
            res = store.load_result("job-orphan")
            self.assertEqual(loaded["state"], "done")
            self.assertEqual(res["verdict"], "fail")
            self.assertEqual(res["reason"], "worker-restarted")


if __name__ == "__main__":
    unittest.main()
