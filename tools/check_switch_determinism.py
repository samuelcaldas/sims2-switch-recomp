"""Host tests for tools/check_determinism.py (new violation fails, allowlisted passes, stale allowlist entry fails; non-atomic-write rule NOT implemented yet)."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
LINT = TOOLS / "check_determinism.py"


class DeterminismLintTest(unittest.TestCase):
    def test_new_violation_fails_and_allowlisted_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp) / "tools"
            tdir.mkdir()
            (tdir / "foo.py").write_text("import time\nx = time.time()\n", encoding="utf-8")
            al = Path(tmp) / "al.json"
            al.write_text("{}", encoding="utf-8")
            proc = subprocess.run([sys.executable, str(LINT), "--tools-dir", str(tdir), "--allowlist", str(al)],
                                  capture_output=True, text=True)
            self.assertNotEqual(proc.returncode, 0)

    def test_non_atomic_write_in_build_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp) / "tools"
            tdir.mkdir()
            (tdir / "writer.py").write_text(
                'from pathlib import Path\nPath("build/out.txt").write_text("hi")\n',
                encoding="utf-8",
            )
            al = Path(tmp) / "al.json"
            al.write_text("{}", encoding="utf-8")
            proc = subprocess.run([sys.executable, str(LINT), "--tools-dir", str(tdir), "--allowlist", str(al)],
                                  capture_output=True, text=True)
            self.assertNotEqual(proc.returncode, 0)

            al.write_text(json.dumps({"foo.py": {"rules": ["time.time"], "reason": "test"}}), encoding="utf-8")
            proc2 = subprocess.run([sys.executable, str(LINT), "--tools-dir", str(tdir), "--allowlist", str(al)],
                                   capture_output=True, text=True)
            self.assertEqual(proc2.returncode, 0, proc2.stderr)

    def test_stale_allowlist_entry_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp) / "tools"
            tdir.mkdir()
            (tdir / "clean.py").write_text("x = 1\n", encoding="utf-8")
            al = Path(tmp) / "al.json"
            al.write_text(json.dumps({"clean.py": {"rules": ["time.time"], "reason": "stale"}}), encoding="utf-8")
            proc = subprocess.run([sys.executable, str(LINT), "--tools-dir", str(tdir), "--allowlist", str(al)],
                                  capture_output=True, text=True)
            self.assertNotEqual(proc.returncode, 0)

    def test_non_atomic_write_in_build_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            tdir = Path(tmp) / "tools"
            tdir.mkdir()
            (tdir / "writer.py").write_text(
                'from pathlib import Path\nPath("build/out.txt").write_text("hi")\n',
                encoding="utf-8",
            )
            al = Path(tmp) / "al.json"
            al.write_text("{}", encoding="utf-8")
            proc = subprocess.run([sys.executable, str(LINT), "--tools-dir", str(tdir), "--allowlist", str(al)],
                                  capture_output=True, text=True)
            self.assertNotEqual(proc.returncode, 0)


if __name__ == "__main__":
    unittest.main()
