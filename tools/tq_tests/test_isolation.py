"""Client commands must write only under TQ_ROOT (a sandboxed agent can write nothing else)."""
import json
import os
import shutil
import subprocess
import sys
import time

from support import TOOLS, TempCase, git, unittest


def snapshot(*roots):
    seen = {}
    for root in roots:
        for directory, _, names in os.walk(root):
            for name in names:
                stat = os.stat(os.path.join(directory, name))
                seen[os.path.join(directory, name)] = (stat.st_size, stat.st_mtime_ns)
    return seen


class ClientIsolationTest(TempCase):
    def setUp(self):
        super().setUp()
        for script in TOOLS.glob("tq*.py"):
            shutil.copy(script, self.main / "tools" / script.name)
        shutil.copy(TOOLS / "switch_emulator_zip.py", self.main / "tools")
        shutil.copy(TOOLS / "tq_versions.json", self.main / "tools")
        (self.main / ".gitignore").write_text("build/\n__pycache__/\n")
        git(self.main, "add", "-A")
        git(self.main, "commit", "-qm", "tq")
        os.utime(self.main / "tools" / "check_ok.py")  # git wants to refresh its index
        self.queue = self.main / "build" / "queue"
        self.scratch = self.base / "tmpdir"
        self.scratch.mkdir()
        self.environment = {"PATH": os.environ["PATH"], "TQ_ROOT": str(self.queue), "TMPDIR": str(self.scratch),
                            "HOME": str(self.scratch)}

    def tq(self, *arguments):
        done = subprocess.run([sys.executable, str(self.main / "tools" / "tq.py"), *arguments], cwd=self.main,
                              env=self.environment, capture_output=True, text=True)
        return done.returncode, done.stdout

    def outside_writes(self, action):
        before = snapshot(self.main, self.scratch)
        action()
        after = snapshot(self.main, self.scratch)
        inside = str(self.queue) + os.sep
        return sorted(path for path in after if after[path] != before.get(path) and not path.startswith(inside))

    def test_client_commands_write_only_under_queue_root(self):
        def exercise():
            accepted = json.loads(self.tq("submit", "check", "--arg", "script=check_ok.py")[1])
            cancelled = json.loads(self.tq("submit", "check", "--arg", "script=check_ok.py", "--no-cache")[1])
            self.tq("cancel", cancelled["id"])
            for command in (("status",), ("status", accepted["id"]), ("list",), ("result", accepted["id"]),
                            ("logs", accepted["id"]), ("wait", accepted["id"], "--timeout", "0.2"),
                            ("watch", "--max-seconds", "1", "--interval", "0.2"),
                            ("status", "--line")):
                self.tq(*command)
        self.assertEqual(self.outside_writes(exercise), [])
        self.assertTrue(any(self.queue.iterdir()))


if __name__ == "__main__":
    unittest.main()
