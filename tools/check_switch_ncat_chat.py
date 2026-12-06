"""Host tests for tools/ncat_chat.sh: unique session names, kind and broadcast routing of `wait`.

Each test runs a private chat room on a free port (never 4444) and stops only the processes it started.
"""
import os
import shutil
import signal
import socket
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parent / "ncat_chat.sh"
CONNECT_SECONDS = 1.5
WAIT_SECONDS = 5


def free_port():
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def stop_group(process):
    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:  # already gone
        pass
    process.wait()


class ChatRoom:
    def __init__(self):
        self.port = free_port()
        self.env = dict(os.environ, NCAT_CHAT_PORT=str(self.port), NCAT_CHAT_LOG="/dev/null")
        self.waiters = []
        self.server = subprocess.Popen(["ncat", "-k", "-l", "127.0.0.1", str(self.port), "--chat"],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        deadline = time.monotonic() + CONNECT_SECONDS
        while time.monotonic() < deadline:
            try:
                with socket.create_connection(("127.0.0.1", self.port), timeout=0.1):
                    break
            except OSError:
                time.sleep(0.02)

    def close(self):
        for process, path, err_path in self.waiters:
            stop_group(process)
            os.unlink(path)
            os.unlink(err_path)
        stop_group(self.server)

    def waiter(self, name):
        """Start `wait NAME` in its own process group with output in a file (an orphan ncat must not hold a pipe)."""
        handle, path = tempfile.mkstemp(suffix=".out")
        err_handle, err_path = tempfile.mkstemp(suffix=".err")
        process = subprocess.Popen(["bash", str(SCRIPT), "wait", name], env=self.env, stdin=subprocess.DEVNULL,
                                   stdout=handle, stderr=err_handle, start_new_session=True)
        os.close(handle)
        os.close(err_handle)
        self.waiters.append((process, path, err_path))
        deadline = time.monotonic() + CONNECT_SECONDS
        while time.monotonic() < deadline:
            if "waiting for a direct message" in Path(err_path).read_text(errors="replace"):
                time.sleep(0.05)
                break
            time.sleep(0.02)
        return process, path, err_path

    def clients(self):
        """Connections the room currently holds (ss on the room's own port)."""
        done = subprocess.run(["ss", "-tnH", "state", "established", "( sport = :%d )" % self.port],
                              capture_output=True, text=True)
        return [line for line in done.stdout.splitlines() if line.strip()]

    def send(self, sender, text):
        subprocess.run(["bash", str(SCRIPT), "send", sender, text], env=self.env, check=True)

    @staticmethod
    def woke(waiter):
        process, path, _ = waiter
        try:
            process.wait(timeout=WAIT_SECONDS)
        except subprocess.TimeoutExpired:
            return None
        return Path(path).read_text()


@unittest.skipUnless(shutil.which("ncat"), "ncat not installed")
class WaitRoutingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.room = ChatRoom()
        cls.addClassCleanup(cls.room.close)

    def assert_wakes(self, waiter_name, message):
        waiter = self.room.waiter(waiter_name)
        self.room.send("sender-1a2b", message)
        output = self.room.woke(waiter)
        self.assertIsNotNone(output, "waiter did not wake")
        self.assertIn("task", output)

    def assert_sleeps(self, waiter_name, sender, message):
        waiter = self.room.waiter(waiter_name)
        self.room.send(sender, message)
        self.room.send("sender-1a2b", f"[sender-1a2b -> {waiter_name}] sentinel")
        output = self.room.woke(waiter)
        self.assertIsNotNone(output, "waiter did not wake on sentinel")
        self.assertNotIn("task", output, "waiter woke on a message not meant for it")
        self.assertIn("sentinel", output)

    def test_exact_session_name_wakes(self):
        self.assert_wakes("codex-aaaa", "[sender-1a2b -> codex-aaaa] task")

    def test_other_session_of_same_kind_does_not_wake(self):
        self.assert_sleeps("codex-aaaa", "sender-1a2b", "[sender-1a2b -> codex-bbbb] task")

    def test_kind_name_reaches_every_session_of_that_kind(self):
        self.assert_wakes("codex-aaaa", "[sender-1a2b -> codex] task")

    def test_kind_name_does_not_reach_another_kind(self):
        self.assert_sleeps("antigravity-cccc", "sender-1a2b", "[sender-1a2b -> codex] task")

    def test_all_reaches_everyone(self):
        self.assert_wakes("antigravity-cccc", "[sender-1a2b -> all] task")

    def test_recipient_list_may_mix_session_and_kind(self):
        self.assert_wakes("claude-1111", "[sender-1a2b -> codex-aaaa, claude] task")

    def test_waiter_exits_after_the_first_message_without_needing_another(self):
        waiter = self.room.waiter("codex-aaaa")
        self.room.send("sender-1a2b", "[sender-1a2b -> codex-aaaa] task")
        self.assertIsNotNone(self.room.woke(waiter), "process kept running after delivering its message")

    def test_legacy_plain_name_still_works(self):
        self.assert_wakes("claude", "[sender-1a2b -> claude] task")

    def test_own_broadcast_does_not_wake_the_sender(self):
        self.assert_sleeps("claude-1111", "claude-1111", "[claude-1111 -> all] task")

    def test_sibling_session_does_receive_a_kind_broadcast(self):
        self.assert_wakes("claude-2222", "[claude-1111 -> claude] task")


class NameTest(unittest.TestCase):
    def test_serve_restarts_room_and_excludes_second_supervisor(self):
        port = free_port()
        with tempfile.TemporaryDirectory() as directory:
            env = dict(os.environ, NCAT_CHAT_PORT=str(port), NCAT_CHAT_LOG=str(Path(directory) / "chat.log"))
            server = subprocess.Popen(["bash", str(SCRIPT), "serve"], env=env,
                                      stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                      start_new_session=True)
            try:
                deadline = time.monotonic() + 3
                child = ""
                while time.monotonic() < deadline:
                    child = subprocess.run(["pgrep", "-P", str(server.pid), "-x", "ncat"],
                                           capture_output=True, text=True).stdout.strip()
                    if child:
                        break
                    time.sleep(0.02)
                self.assertTrue(child, "server did not start ncat")
                second = subprocess.run(["bash", str(SCRIPT), "serve"], env=env,
                                        capture_output=True, text=True, timeout=2)
                self.assertNotEqual(second.returncode, 0)
                os.kill(int(child), signal.SIGKILL)
                deadline = time.monotonic() + 3
                while time.monotonic() < deadline:
                    replacement = subprocess.run(["pgrep", "-P", str(server.pid), "-x", "ncat"],
                                                 capture_output=True, text=True).stdout.strip()
                    if replacement and replacement != child:
                        with socket.socket() as probe:
                            if probe.connect_ex(("127.0.0.1", port)) == 0:
                                break
                    time.sleep(0.02)
                else:
                    self.fail("room did not return after server exit")
            finally:
                stop_group(server)

    def test_wait_reconnects_when_the_room_restarts(self):
        """The supervisor restarts a dead room within a second; a waiting session must not be lost with it (E: waits kept dropping)."""
        room = ChatRoom()
        room.env["NCAT_CHAT_WAIT_RETRY_SECONDS"] = "10"
        try:
            waiter = room.waiter("codex-aaaa")
            stop_group(room.server)
            time.sleep(0.5)
            room.server = subprocess.Popen(["ncat", "-k", "-l", "127.0.0.1", str(room.port), "--chat"],
                                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline and not room.clients():
                time.sleep(0.05)
            self.assertTrue(room.clients(), "wait did not reconnect to the restarted room")
            room.send("sender-1a2b", "[sender-1a2b -> codex-aaaa] after restart")
            output = room.woke(waiter)
            self.assertIsNotNone(output, "waiter did not wake after the room restarted")
            self.assertIn("after restart", output)
            self.assertEqual(waiter[0].returncode, 0)
        finally:
            room.close()

    def test_wait_reconnects_when_the_room_drops_the_connection_with_a_reset(self):
        """A crashing room resets its clients (ncat exits 1, not 0); that is still a connection that had been up."""
        import struct
        room = ChatRoom()
        room.env["NCAT_CHAT_WAIT_RETRY_SECONDS"] = "10"
        stop_group(room.server)
        fake = socket.socket()
        fake.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        fake.bind(("127.0.0.1", room.port))
        fake.listen(1)
        try:
            waiter = room.waiter("codex-aaaa")
            client, _ = fake.accept()
            client.sendall(b"<announce> 127.0.0.1:1 is connected as <user1>.\n")
            time.sleep(0.2)
            client.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
            client.close()                                   # RST
            fake.close()
            time.sleep(0.5)
            room.server = subprocess.Popen(["ncat", "-k", "-l", "127.0.0.1", str(room.port), "--chat"],
                                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline and not room.clients():
                time.sleep(0.05)
            self.assertTrue(room.clients(), "wait gave up after a reset instead of reconnecting")
            room.send("sender-1a2b", "[sender-1a2b -> codex-aaaa] after reset")
            output = room.woke(waiter)
            self.assertIsNotNone(output, "waiter did not wake after the reset")
            self.assertIn("after reset", output)
        finally:
            fake.close()
            room.close()

    def test_wait_reports_room_closure(self):
        room = ChatRoom()
        room.env["NCAT_CHAT_WAIT_RETRY_SECONDS"] = "1"          # the room stays closed: give up after one second
        try:
            waiter = room.waiter("codex-aaaa")
            room.server.terminate()
            room.server.wait(timeout=5)
            self.assertIsNotNone(room.woke(waiter), "wait did not exit when the room closed")
            self.assertEqual(waiter[0].returncode, 1)
            self.assertNotIn("unbound variable", Path(waiter[2]).read_text())
        finally:
            room.close()

    def test_wait_reports_closed_room_without_unbound_variable(self):
        port = free_port()
        env = dict(os.environ, NCAT_CHAT_HOST="127.0.0.1", NCAT_CHAT_PORT=str(port))
        result = subprocess.run(["bash", str(SCRIPT), "wait", "codex-aaaa"],
                                env=env, capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 1)
        self.assertNotIn("unbound variable", result.stderr)

    @staticmethod
    def generate(kind):
        return subprocess.run(["bash", str(SCRIPT), "name", kind], capture_output=True, text=True)

    def test_name_is_kind_plus_hex_suffix_and_varies_between_calls(self):
        names = [self.generate("codex") for _ in range(6)]
        self.assertTrue(all(done.returncode == 0 for done in names))
        for done in names:
            self.assertRegex(done.stdout.strip(), r"^codex-[0-9a-f]{4}$")
        self.assertGreater(len({done.stdout for done in names}), 1)

    def test_invalid_kind_is_rejected(self):
        self.assertNotEqual(self.generate("bad name!").returncode, 0)
        self.assertNotEqual(self.generate("").returncode, 0)
        self.assertNotEqual(self.generate("all").returncode, 0)


if __name__ == "__main__":
    unittest.main()

