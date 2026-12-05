"""Host test: emulator_script(True) includes SDMC log dump markers."""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import run_switch_emulator  # noqa: E402


class EmulatorSdmcDumpTest(unittest.TestCase):
    def test_sdmc_script_includes_log_dump_markers(self):
        script = run_switch_emulator.emulator_script(with_sdmc=True)
        self.assertIn("=== SDMC ls BEGIN ===", script)
        self.assertIn("sims2-log.txt", script)
        self.assertIn("sims2-log.prev.txt", script)


if __name__ == "__main__":
    unittest.main()
