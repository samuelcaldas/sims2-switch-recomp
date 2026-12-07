#!/usr/bin/env python3
"""Host tests for tools/ncat_chat_inbox.sh: persistent per-session inbox fed from a real local ncat chat room."""
from __future__ import annotations

import os
import socket
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
CHAT = TOOLS / "ncat_chat.sh"
INBOX = TOOLS / "ncat_chat_inbox.sh"


def free_port() -> int:
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


class InboxTest(unittest.TestCase):
    def setUp(self) -> None:
        self.port = free_port()
        self.directory = tempfile.mkdtemp(prefix="ncat-inbox-test-")
        self.env = dict(os.environ, NCAT_CHAT_PORT=str(self.port), NCAT_CHAT_HOST="127.0.0.1",
                        NCAT_INBOX_DIR=self.directory, NCAT_CHAT_LOG=str(Path(self.directory) / "room.log"))
        self.server = self.start_server()
        self.addCleanup(self.stop_everything)

    def start_server(self) -> subprocess.Popen:
        server = subprocess.Popen(["ncat", "-k", "-l", "127.0.0.1", str(self.port), "--chat"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(50):
            with socket.socket() as probe:
                if probe.connect_ex(("127.0.0.1", self.port)) == 0:
                    return server
            time.sleep(0.1)
        raise RuntimeError("test ncat server did not start")

    def stop_everything(self) -> None:
        subprocess.run([str(INBOX), "stop", "alice"], env=self.env, capture_output=True)
        self.server.terminate()
        self.server.wait()

    def run_inbox(self, *arguments: str) -> subprocess.CompletedProcess:
        return subprocess.run([str(INBOX), *arguments], env=self.env, capture_output=True, text=True, timeout=30)

    def say(self, text: str) -> None:
        subprocess.run([str(CHAT), "send", "bob", text], env=self.env, check=True, capture_output=True)

    def drain_until(self, expected: int) -> list[str]:
        lines: list[str] = []
        for _ in range(60):
            lines += [line for line in self.run_inbox("drain", "alice").stdout.splitlines() if line]
            if len(lines) >= expected:
                break
            time.sleep(0.2)
        return lines

    def test_addressed_messages_are_kept_and_drained_once(self) -> None:
        self.assertEqual(self.run_inbox("start", "alice").returncode, 0)
        time.sleep(0.5)
        self.say("[bob -> alice] first")
        self.say("[bob -> carol] not for alice")
        self.say("[bob -> all] broadcast")
        lines = self.drain_until(2)
        self.assertEqual(len(lines), 2, lines)
        self.assertIn("first", lines[0])
        self.assertIn("broadcast", lines[1])
        self.assertEqual(self.run_inbox("drain", "alice").stdout.strip(), "")

    def test_messages_between_drains_are_not_lost(self) -> None:
        self.run_inbox("start", "alice")
        time.sleep(0.5)
        for number in range(3):
            self.say("[bob -> alice] m%d" % number)
        lines = self.drain_until(3)
        self.assertEqual([line.rsplit("] ", 1)[1] for line in lines], ["m0", "m1", "m2"])

    def group_size(self, group: str) -> int:
        out = subprocess.run(["pgrep", "-c", "-g", group], capture_output=True, text=True)
        return int(out.stdout.strip() or "0")

    def test_start_is_idempotent_and_status_reports_running(self) -> None:
        self.run_inbox("start", "alice")
        time.sleep(0.5)
        first = self.run_inbox("status", "alice").stdout
        self.assertIn("running", first)
        group = first.split()[1]
        before = self.group_size(group)
        self.assertGreater(before, 0)
        self.run_inbox("start", "alice")
        time.sleep(0.5)
        self.assertEqual(self.run_inbox("status", "alice").stdout, first)
        self.assertEqual(self.group_size(group), before)
        self.run_inbox("stop", "alice")
        time.sleep(0.5)
        self.assertIn("stopped", self.run_inbox("status", "alice").stdout)
        self.assertEqual(self.group_size(group), 0)

    def test_listener_reconnects_after_room_restart(self) -> None:
        self.run_inbox("start", "alice")
        time.sleep(0.5)
        self.server.terminate()
        self.server.wait()
        self.server = self.start_server()
        time.sleep(3)
        self.say("[bob -> alice] after restart")
        lines = self.drain_until(1)
        self.assertEqual(len(lines), 1, lines)

    def test_hook_starts_listener_and_prints_pending_messages(self) -> None:
        self.assertEqual(self.run_inbox("hook", "alice").returncode, 0)
        time.sleep(0.5)
        self.say("[bob -> alice] via hook")
        for _ in range(40):
            out = self.run_inbox("hook", "alice").stdout
            if "via hook" in out:
                self.assertIn("ncat_chat", out.splitlines()[0])
                # Codex tries to parse hook stdout that starts with a JSON character and fails the hook.
                self.assertNotIn(out[0], "[{")
                return
            time.sleep(0.2)
        self.fail("hook never printed the pending message")

    def test_hook_by_kind_uses_the_registered_session(self) -> None:
        self.run_inbox("register", "alice")
        self.assertEqual(self.run_inbox("hook", "alice").returncode, 0)
        time.sleep(0.5)
        self.say("[bob -> alice] by kind")
        for _ in range(40):
            if "by kind" in self.run_inbox("hook", "alice").stdout:
                return
            time.sleep(0.2)
        self.fail("hook by registered name never printed the message")

    def test_default_inbox_dir_ignores_xdg_runtime_dir(self) -> None:
        """A hook may run with another environment than the shell that registered the session."""
        env = {key: value for key, value in self.env.items() if key not in ("NCAT_INBOX_DIR", "XDG_RUNTIME_DIR")}
        env["XDG_RUNTIME_DIR"] = self.directory
        other = dict(env)
        other.pop("XDG_RUNTIME_DIR")
        subprocess.run([str(INBOX), "start", "zed"], env=env, capture_output=True)
        try:
            time.sleep(0.5)
            status = subprocess.run([str(INBOX), "status", "zed"], env=other, capture_output=True, text=True).stdout
            self.assertIn("running", status)
        finally:
            subprocess.run([str(INBOX), "stop", "zed"], env=other, capture_output=True)

    def test_codex_wakeup_queues_addressed_messages(self) -> None:
        fake = Path(self.directory) / "codex"
        fake.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$NCAT_INBOX_DIR/queued"\n')
        fake.chmod(0o755)
        self.env["PATH"] = self.directory + os.pathsep + self.env["PATH"]
        self.env["CODEX_THREAD_ID"] = "test-thread"
        self.assertEqual(self.run_inbox("enable-wakeup", "alice").returncode, 0)
        self.run_inbox("start", "alice")
        time.sleep(0.5)
        self.say("[bob -> alice] wake up")
        for _ in range(50):
            queued = Path(self.directory) / "queued"
            if queued.exists():
                self.assertIn("queue --thread test-thread --resume", queued.read_text())
                self.assertIn("ncat_codex_history.py read alice", queued.read_text())
                self.assertIn("wake up", self.drain_until(1)[0])
                return
            time.sleep(0.1)
        self.fail("message did not wake the Codex thread")


if __name__ == "__main__":
    unittest.main()
