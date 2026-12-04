"""Host tests for tools/switch_link_report.py (TDD)."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SCRIPT = TOOLS / "switch_link_report.py"

FIXTURE_MAP = """\
Memory Configuration

Name             Origin             Length             Attributes
*default*        0x0000000000000000 0xffffffffffffffff

Linker script and memory map

.text           0x0000000000000000  0x06400000
 *(.text.unlikely .text.*_unlikely .text.unlikely.*)
 *(.text .stub .text.* .gnu.linkonce.t.*)
 .text.big_func
                0x0000000000001000   0x00020000 build/gen/big.o
                0x0000000000001000                big_func
 .text.small_func
                0x0000000000021000   0x00000400 build/gen/small.o
                0x0000000000021000                small_func
 .text.veneer   0x00000000063ff000        0x8 linker stubs
                0x00000000063ff000                __big_func_veneer
                0x00000000063ff008                __small_func_veneer

.rodata         0x0000000006400000   0x00100000
"""


class SwitchLinkReportTest(unittest.TestCase):
    def test_parses_fixture_map_and_computes_headroom(self):
        with tempfile.TemporaryDirectory() as tmp:
            map_path = Path(tmp) / "test.map"
            map_path.write_text(FIXTURE_MAP, encoding="utf-8")
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), str(map_path), "--json"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            data = json.loads(proc.stdout)
            self.assertEqual(data["text_bytes"], 0x06400000)
            self.assertEqual(data["veneer_count"], 2)
            self.assertEqual(data["largest_functions"][0]["name"], "big_func")
            self.assertEqual(data["largest_functions"][0]["size"], 0x20000)
            # 128 MiB (0x08000000) - 100 MiB (0x06400000) = 28 MiB
            self.assertAlmostEqual(data["headroom_mib"], 28.0, places=2)

    def test_gate_fails_when_headroom_below_threshold(self):
        with tempfile.TemporaryDirectory() as tmp:
            map_path = Path(tmp) / "test.map"
            map_path.write_text(FIXTURE_MAP, encoding="utf-8")
            proc = subprocess.run(
                [
                    sys.executable,
                    str(SCRIPT),
                    str(map_path),
                    "--min-headroom-mib",
                    "30.0",
                ],
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(proc.returncode, 0)


if __name__ == "__main__":
    unittest.main()
