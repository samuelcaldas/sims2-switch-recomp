#!/usr/bin/env python3
"""Host test: prepare_worktree.py is idempotent across two runs even with 0444 objects."""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "prepare_worktree.py"


class PrepareWorktreeIdempotentTest(unittest.TestCase):
    def test_twice_with_readonly_0444_objects(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            main_root = tmp_path / "main"
            wt = tmp_path / "wt"
            obj_dir = main_root / "build" / "switch" / "gen" / "obj"
            obj_dir.mkdir(parents=True)
            obj = obj_dir / "a.o"
            obj.write_bytes(b"OBJ")
            os.chmod(obj, 0o444)
            wt.mkdir()

            cmd = [sys.executable, str(SCRIPT), "--main-root", str(main_root),
                   "--worktree", str(wt), "--no-submodules"]
            p1 = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(p1.returncode, 0, p1.stderr)
            p2 = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(p2.returncode, 0, p2.stderr)
            self.assertTrue((wt / "build" / "switch" / "gen" / "obj" / "a.o").is_file())


if __name__ == "__main__":
    unittest.main()
