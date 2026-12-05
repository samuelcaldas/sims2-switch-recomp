"""Host tests for tq_kinds check_all group=fast|slow argument."""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
import tq_kinds  # noqa: E402


class TqCheckAllGroupTest(unittest.TestCase):
    def test_build_check_all_passes_fast_and_slow_flags(self):
        kind = tq_kinds.REGISTRY["check_all"]
        inv_fast = tq_kinds.build_check_all({"require_all": False, "group": "fast"}, Path("."), {}, "j1")
        inv_slow = tq_kinds.build_check_all({"require_all": False, "group": "slow"}, Path("."), {}, "j2")
        self.assertIn("--fast", inv_fast.argv)
        self.assertIn("--slow", inv_slow.argv)
        self.assertIn("group", kind.schema)


if __name__ == "__main__":
    unittest.main()
