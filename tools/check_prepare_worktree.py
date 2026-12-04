#!/usr/bin/env python3
"""Verify that tools/prepare_worktree.py prepares a fresh worktree so check_guest_mem_routing.py passes."""
from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        wt = Path(tmp) / "wt"
        subprocess.run(
            ["git", "-C", str(ROOT), "worktree", "add", "--detach", str(wt), "HEAD"],
            check=True, capture_output=True, text=True,
        )
        try:
            subprocess.run(
                [sys.executable, str(ROOT / "tools" / "prepare_worktree.py"),
                 "--main-root", str(ROOT), "--worktree", str(wt)],
                check=True,
            )
            subprocess.run(
                [sys.executable, str(wt / "tools" / "check_guest_mem_routing.py")],
                cwd=wt,
                check=True,
            )
        finally:
            subprocess.run(
                ["git", "-C", str(ROOT), "worktree", "remove", "--force", str(wt)],
                capture_output=True, text=True,
            )
    print("PASS: check_prepare_worktree")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
