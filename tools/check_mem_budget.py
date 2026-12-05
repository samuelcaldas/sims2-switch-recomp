#!/usr/bin/env python3
"""Host test: mem_budget.py tracks changes to SWITCH_BACKING_POOL_BYTES in backing_config.h."""
from __future__ import annotations

import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "mem_budget.py"


class MemBudgetTest(unittest.TestCase):
    def test_tracks_changed_backing_pool_in_header(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            fake_h = tmp_path / "backing_config.h"
            orig = (ROOT / "switch" / "platform" / "backing_config.h").read_text(encoding="utf-8")
            fake_h.write_text(
                re.sub(r"#define SWITCH_BACKING_POOL_BYTES \(\d+ull << 20\)",
                       "#define SWITCH_BACKING_POOL_BYTES (512ull << 20)", orig),
                encoding="utf-8",
            )
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--backing-config", str(fake_h)],
                capture_output=True, text=True, check=True,
            )
            data = json.loads(proc.stdout)
            self.assertEqual(data["components_mib"]["backing_pool"], 512.0)


if __name__ == "__main__":
    unittest.main()
