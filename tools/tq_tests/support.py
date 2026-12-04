"""Shared fixtures for the test queue unit tests (stdlib only)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))


def git(directory, *arguments):
    subprocess.run(["git", "-C", str(directory), *arguments], check=True, capture_output=True,
                   env={"GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@t", "GIT_COMMITTER_NAME": "t",
                        "GIT_COMMITTER_EMAIL": "t@t", "PATH": "/usr/bin:/bin:/usr/local/bin",
                        "HOME": str(directory)})


class TempCase(unittest.TestCase):
    """Creates a temporary main checkout (git repo with tools/) and a queue root."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name).resolve()
        self.main = self.base / "main"
        (self.main / "tools").mkdir(parents=True)
        (self.main / "tools" / "check_ok.py").write_text("print('ok')\n")
        (self.main / "tools" / "check_bad.py").write_text("import sys; print('boom'); sys.exit(1)\n")
        git(self.main, "init", "-q")
        git(self.main, "add", "-A")
        git(self.main, "commit", "-qm", "init")
        self.root = self.base / "queue"
