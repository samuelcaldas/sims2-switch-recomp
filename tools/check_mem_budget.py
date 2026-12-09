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
            chunk_mib = int(re.search(r"#define SWITCH_CHUNK_BYTES \((\d+)u << 20\)", orig).group(1))
            updated = re.sub(r"#define SWITCH_BACKING_POOL_BYTES \(\d+ull << 20\)",
                             f"#define SWITCH_BACKING_POOL_BYTES ({4 * chunk_mib}ull << 20)", orig)
            updated = re.sub(r"#define SWITCH_CODEMEM_MAX_OBJECTS \d+u",
                             "#define SWITCH_CODEMEM_MAX_OBJECTS 4u", updated)
            fake_h.write_text(updated, encoding="utf-8")
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--backing-config", str(fake_h)],
                capture_output=True, text=True, check=True,
            )
            data = json.loads(proc.stdout)
            self.assertEqual(data["components_mib"]["backing_pool"], 4.0 * chunk_mib)

    def test_codemem_max_objects_times_chunk_equals_pool(self) -> None:
        proc = subprocess.run(
            [sys.executable, str(SCRIPT)],
            capture_output=True, text=True, check=True,
        )
        data = json.loads(proc.stdout)
        self.assertEqual(data["codemem_max_objects"], 8)
        self.assertEqual(data["chunk_mib"], 256.0)
        self.assertEqual(data["backing_min_chunks"], 4)
        self.assertEqual(data["min_pool_mib"], 1024.0)
        self.assertEqual(data["headroom_mib"]["reserve_kept_by_pool_plan_mib"], 1024.0)
        self.assertGreater(data["headroom_mib"]["slack_at_max_pool_mib"], 0)
        self.assertEqual(data["codemem_max_objects"] * data["chunk_mib"], data["components_mib"]["backing_pool"])

        with tempfile.TemporaryDirectory() as tmp:
            bad_h = Path(tmp) / "backing_config.h"
            orig = (ROOT / "switch" / "platform" / "backing_config.h").read_text(encoding="utf-8")
            bad_h.write_text(
                re.sub(r"#define SWITCH_CODEMEM_MAX_OBJECTS \d+u",
                       "#define SWITCH_CODEMEM_MAX_OBJECTS 12u", orig),
                encoding="utf-8",
            )
            bad_proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--backing-config", str(bad_h)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(bad_proc.returncode, 0)


if __name__ == "__main__":
    unittest.main()
