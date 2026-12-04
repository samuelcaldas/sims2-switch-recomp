"""Host tests for tools/switch_symbolize.py (TDD)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SCRIPT = TOOLS / "switch_symbolize.py"

FIXTURE_MAP = """\
.text           0x0000000000000000  0x00010000
 .text.func_alpha
                0x0000000000001000   0x00000200 build/gen/a.o
                0x0000000000001000                func_alpha
 .text.func_beta
                0x0000000000001200   0x00000100 build/gen/b.o
                0x0000000000001200                func_beta
"""


class SwitchSymbolizeTest(unittest.TestCase):
    def test_symbolizes_offset_and_stop_line(self):
        with tempfile.TemporaryDirectory() as tmp:
            map_path = Path(tmp) / "test.map"
            map_path.write_text(FIXTURE_MAP, encoding="utf-8")
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), str(map_path), "0x1240"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn("func_beta+0x40", proc.stdout)


if __name__ == "__main__":
    unittest.main()
