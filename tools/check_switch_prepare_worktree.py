"""Host tests for tools/prepare_worktree.py (TDD)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SCRIPT = TOOLS / "prepare_worktree.py"


class PrepareWorktreeTest(unittest.TestCase):
    def test_seeds_missing_caches_and_skips_existing(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "main"
            dst = tmp_path / "wt"
            (src / "build" / "switch" / "gen").mkdir(parents=True)
            (src / "build" / "switch" / "gen" / "a.o").write_bytes(b"OBJ_A")
            (src / "build" / "switch" / "gen-patched").mkdir(parents=True)
            (src / "build" / "switch" / "gen-patched" / "b.o").write_bytes(b"OBJ_B")

            # Pre-populate gen-patched in dst so it must NOT be overwritten
            (dst / "build" / "switch" / "gen-patched").mkdir(parents=True)
            (dst / "build" / "switch" / "gen-patched" / "b.o").write_bytes(b"KEEP_ME")

            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--main-root", str(src), "--worktree", str(dst), "--no-submodules"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual((dst / "build" / "switch" / "gen" / "a.o").read_bytes(), b"OBJ_A")
            self.assertEqual((dst / "build" / "switch" / "gen-patched" / "b.o").read_bytes(), b"KEEP_ME")
            self.assertIn("seeded: gen", proc.stdout)
            self.assertIn("skipped (exists): gen-patched", proc.stdout)


if __name__ == "__main__":
    unittest.main()
