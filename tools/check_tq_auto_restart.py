#!/usr/bin/env python3
"""Host unit tests for ensure_daemon auto-restart when stale + idle (TDD)."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tq_daemon  # noqa: E402


class AutoRestartTest(unittest.TestCase):
    def test_stale_and_idle_restarts_daemon(self) -> None:
        ctx = mock.MagicMock()
        ctx.store.list_jobs.return_value = []
        with mock.patch.object(tq_daemon, "running_pid", side_effect=[111, 222]), \
             mock.patch.object(tq_daemon.tq_daemon_info, "daemon_state", side_effect=[{"daemon_stale": True}, {"daemon_stale": False}]), \
             mock.patch.object(tq_daemon.tq_daemon_info, "daemon_source", return_value="tq.py"), \
             mock.patch.object(tq_daemon, "stop_pid") as stop_mock, \
             mock.patch.object(tq_daemon, "spawn") as spawn_mock:
            doc = tq_daemon.ensure_daemon(ctx)
        stop_mock.assert_called_once_with(111)
        spawn_mock.assert_called_once_with(ctx)
        self.assertEqual(doc["daemon"], "restarted")
        self.assertEqual(doc["pid"], 222)

    def test_stale_and_busy_does_not_restart(self) -> None:
        ctx = mock.MagicMock()
        ctx.store.list_jobs.return_value = [{"id": "job1", "state": "running"}]
        with mock.patch.object(tq_daemon, "running_pid", return_value=111), \
             mock.patch.object(tq_daemon.tq_daemon_info, "daemon_state", return_value={"daemon_stale": True}), \
             mock.patch.object(tq_daemon.tq_daemon_info, "daemon_source", return_value="tq.py"), \
             mock.patch.object(tq_daemon, "stop_pid") as stop_mock, \
             mock.patch.object(tq_daemon, "spawn") as spawn_mock:
            doc = tq_daemon.ensure_daemon(ctx)
        stop_mock.assert_not_called()
        spawn_mock.assert_not_called()
        self.assertEqual(doc["daemon"], "running")
        self.assertTrue(doc.get("stale"))


class RealStoreIdleTest(unittest.TestCase):
    """queue_is_idle must work against the real Store API, not a mock."""

    def _context(self, root, states):
        import types
        from tq_store import Store
        store = Store(root)
        for index, state in enumerate(states):
            store.write_json(Path(root) / "jobs" / ("j%d.json" % index),
                             {"id": "j%d" % index, "state": state, "submitted_epoch": index})
        return types.SimpleNamespace(store=store)

    def test_idle_with_only_finished_jobs(self) -> None:
        import tempfile
        with tempfile.TemporaryDirectory() as root:
            self.assertTrue(tq_daemon.queue_is_idle(self._context(root, ["done", "cancelled"])))

    def test_busy_with_a_running_or_queued_job(self) -> None:
        import tempfile
        for state in ("running", "queued"):
            with tempfile.TemporaryDirectory() as root:
                self.assertFalse(tq_daemon.queue_is_idle(self._context(root, ["done", state])))


class RealStopPidTest(unittest.TestCase):
    """stop_pid must really terminate a process (mocks hid a missing import)."""

    def test_stop_pid_terminates_a_live_process(self) -> None:
        import subprocess
        child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])
        try:
            tq_daemon.stop_pid(child.pid)
            self.assertIsNotNone(child.wait(timeout=5))
        finally:
            child.kill()
            child.wait()


if __name__ == "__main__":
    unittest.main()
