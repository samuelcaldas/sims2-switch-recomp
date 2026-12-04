import subprocess
from pathlib import Path
from unittest import mock

from support import TempCase, git, unittest
import tq_daemon
import tq_daemon_info
from tq_commands import status_document
from tq_context import context_from_environment, make_context
from tq_errors import DaemonError


class DaemonScriptTest(TempCase):
    def setUp(self):
        super().setUp()
        (self.main / "tools" / "tq.py").write_text("print('daemon')\n")
        self.context = make_context(self.main, self.root, {})

    def test_script_is_the_main_checkout_even_from_a_worktree(self):
        git(self.main, "worktree", "add", "-q", str(self.main / ".worktrees" / "w"), "-b", "w")
        from_worktree = context_from_environment({"TQ_ROOT": str(self.root)}, self.main / ".worktrees" / "w")
        self.assertEqual(tq_daemon.daemon_script(from_worktree), self.main / "tools" / "tq.py")

    def test_missing_main_script_is_a_daemon_error(self):
        (self.main / "tools" / "tq.py").unlink()
        with self.assertRaises(DaemonError):
            tq_daemon.daemon_script(self.context)

    def test_spawn_runs_the_main_script_not_the_running_code(self):
        with mock.patch.object(tq_daemon.subprocess, "Popen") as popen:
            tq_daemon.spawn(self.context)
        argv = popen.call_args[0][0]
        self.assertEqual(argv[1:], [str(self.main / "tools" / "tq.py"), "daemon"])

    def test_blocked_spawn_explains_how_to_start_outside_the_sandbox(self):
        with mock.patch.object(tq_daemon.subprocess, "Popen", side_effect=PermissionError("denied")):
            with self.assertRaises(DaemonError) as caught:
                tq_daemon.spawn(self.context)
        self.assertIn("systemd", str(caught.exception))
        self.assertIn("nohup python3 tools/tq.py daemon &", str(caught.exception))

    def test_unreachable_daemon_error_mentions_outside_sandbox(self):
        with mock.patch.object(tq_daemon, "spawn"), mock.patch.object(tq_daemon, "START_WAIT_SECONDS", 0.2):
            with self.assertRaises(DaemonError) as caught:
                tq_daemon.ensure_daemon(self.context)
        self.assertIn("outside the sandbox", str(caught.exception))


class StalenessTest(TempCase):
    def test_stale_when_path_missing_or_not_main(self):
        main_script = self.main / "tools" / "tq.py"
        main_script.write_text("")
        self.assertFalse(tq_daemon_info.is_stale(str(main_script), self.main))
        self.assertTrue(tq_daemon_info.is_stale(str(self.base / "gone" / "tq.py"), self.main))
        other = self.base / "other.py"
        other.write_text("")
        self.assertTrue(tq_daemon_info.is_stale(str(other), self.main))

    def test_unknown_source_is_not_reported_stale(self):
        self.assertFalse(tq_daemon_info.is_stale(None, self.main))

    def test_source_file_written_while_lock_held_and_removed_after(self):
        context = make_context(self.main, self.root, {})
        with tq_daemon.hold_daemon_lock(context):
            pid = tq_daemon.running_pid(context)
            self.assertEqual(tq_daemon_info.daemon_source(context, pid), str(Path(tq_daemon.__file__).resolve().parent / "tq.py"))
            document = status_document(context, None, pid)
            self.assertIn("daemon_source", document)
            self.assertIn("daemon_stale", document)
        self.assertFalse((self.root / "daemon.source").exists())

    def test_source_falls_back_to_process_command_line(self):
        script = self.base / "old" / "tq.py"
        script.parent.mkdir()
        script.write_text("import time; time.sleep(30)\n")
        child = subprocess.Popen(["python3", str(script), "daemon"])
        self.addCleanup(child.wait)
        self.addCleanup(child.kill)
        context = make_context(self.main, self.root, {})
        self.assertEqual(tq_daemon_info.daemon_source(context, child.pid), str(script))


if __name__ == "__main__":
    unittest.main()
