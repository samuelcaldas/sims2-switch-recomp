#!/usr/bin/env python3
"""Host unit tests for ensure_daemon auto-restart using real Store, Context, and child process."""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import tq_context  # noqa: E402
import tq_daemon  # noqa: E402
import tq_store  # noqa: E402


class AutoRestartTest(unittest.TestCase):
    def _setup_env(self, tmp_path: Path):
        tools_dir = tmp_path / "tools"
        tools_dir.mkdir()
        (tools_dir / "tq.py").write_text(
            "import fcntl, sys, time\nf = open(sys.argv[2], 'w')\nfcntl.flock(f, fcntl.LOCK_EX)\ntime.sleep(30)\n",
            encoding="utf-8",
        )
        store = tq_store.Store(tmp_path / "queue")
        ctx = tq_context.Context(store, tmp_path, {})
        proc = subprocess.Popen([sys.executable, str(tools_dir / "tq.py"), "daemon", str(store.root / "daemon.lock")])
        time.sleep(0.2)
        pid_file = store.root / "daemon.pid"
        pid_file.write_text(f"{proc.pid}\n", encoding="utf-8")
        now = time.time()
        os.utime(pid_file, (now - 30, now - 30))
        os.utime(tools_dir / "tq.py", (now, now))
        return ctx, store, pid_file, proc

    def test_stale_and_idle_restarts_real_child_daemon(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ctx, store, pid_file, proc1 = self._setup_env(Path(tmp))
            proc2 = subprocess.Popen([sys.executable, str(Path(tmp) / "tools" / "tq.py"), "daemon", str(store.root / "daemon.lock")])
            time.sleep(0.2)

            def fake_spawn(c):
                pid_file.write_text(f"{proc2.pid}\n", encoding="utf-8")

            try:
                with mock.patch.object(tq_daemon, "spawn", side_effect=fake_spawn) as spawn_mock:
                    doc = tq_daemon.ensure_daemon(ctx)
                spawn_mock.assert_called_once_with(ctx)
                self.assertEqual(doc["daemon"], "restarted")
                self.assertEqual(doc["pid"], proc2.pid)
                self.assertIsNotNone(proc1.wait(timeout=3))
            finally:
                for p in (proc1, proc2):
                    if p.poll() is None:
                        p.kill()
                        p.wait()

    def test_stale_and_busy_does_not_restart_real_child_daemon(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            ctx, store, pid_file, proc1 = self._setup_env(Path(tmp))
            (store.root / "jobs" / "job1.json").write_text('{"id":"job1","state":"running","submitted_epoch":1.0}', encoding="utf-8")
            try:
                with mock.patch.object(tq_daemon, "spawn") as spawn_mock:
                    doc = tq_daemon.ensure_daemon(ctx)
                spawn_mock.assert_not_called()
                self.assertEqual(doc["daemon"], "running")
                self.assertEqual(doc["pid"], proc1.pid)
                self.assertTrue(doc.get("stale"))
                self.assertIsNone(proc1.poll())
            finally:
                if proc1.poll() is None:
                    proc1.kill()
                    proc1.wait()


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
