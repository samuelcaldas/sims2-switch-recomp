"""Host test: tq_execute.is_cacheable only caches pass verdicts."""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS))
import tq_execute  # noqa: E402


class TqCachePolicyTest(unittest.TestCase):
    def test_fail_build_error_not_cached_pass_cached(self):
        job = {"kind": "build_nro", "args": {}}
        self.assertFalse(tq_execute.is_cacheable({"verdict": "fail", "reason": "build-error"}, job))
        self.assertTrue(tq_execute.is_cacheable({"verdict": "pass", "reason": "ok"}, job))


if __name__ == "__main__":
    unittest.main()
