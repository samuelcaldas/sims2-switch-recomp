from support import TempCase, unittest
from tq_cache import git_block, cache_key
from tq_scheduler import Limits, pick_next


class CacheTest(TempCase):
    def key(self):
        block = git_block(self.main)
        return cache_key("check", {"script": "check_ok.py"}, block, {}, {"tq": "1"})

    def test_key_is_stable_and_changes_with_dirty_diff(self):
        first = self.key()
        self.assertEqual(first, self.key())
        self.assertFalse(git_block(self.main)["dirty"])
        (self.main / "tools" / "check_ok.py").write_text("print('changed')\n")
        self.assertTrue(git_block(self.main)["dirty"])
        self.assertNotEqual(first, self.key())

    def test_untracked_file_changes_key(self):
        first = self.key()
        (self.main / "new.txt").write_text("a")
        second = self.key()
        self.assertNotEqual(first, second)
        (self.main / "new.txt").write_text("b")
        self.assertNotEqual(second, self.key())

    def test_key_changes_with_args_inputs_and_versions(self):
        block = git_block(self.main)
        base = cache_key("check", {"a": 1}, block, {}, {"tq": "1"})
        self.assertNotEqual(base, cache_key("check", {"a": 2}, block, {}, {"tq": "1"}))
        self.assertNotEqual(base, cache_key("check", {"a": 1}, block, {"nro": "x"}, {"tq": "1"}))
        self.assertNotEqual(base, cache_key("check", {"a": 1}, block, {}, {"tq": "2"}))
        self.assertNotEqual(base, cache_key("other", {"a": 1}, block, {}, {"tq": "1"}))


def job(identifier, resource, priority=0):
    return {"id": identifier, "resource": resource, "priority": priority}


class SchedulerTest(unittest.TestCase):
    limits = Limits(heavy=1, emulator=1, light=4, allow_overlap=False, max_load=8.0)

    def test_fifo_within_priority_and_priority_wins(self):
        queued = [job("a", "light"), job("b", "light", 5)]
        self.assertEqual(pick_next(queued, [], self.limits, 0.0).identifier, "b")

    def test_class_limits(self):
        queued = [job("h2", "heavy")]
        self.assertIsNone(pick_next(queued, [job("h1", "heavy")], self.limits, 0.0).identifier)
        lights = [job("l%d" % n, "light") for n in range(4)]
        self.assertIsNone(pick_next([job("l5", "light")], lights, self.limits, 0.0).identifier)

    def test_heavy_and_emulator_do_not_overlap_unless_allowed(self):
        self.assertIsNone(pick_next([job("e", "emulator")], [job("h", "heavy")], self.limits, 0.0).identifier)
        allowed = Limits(1, 1, 4, True, 8.0)
        self.assertEqual(pick_next([job("e", "emulator")], [job("h", "heavy")], allowed, 0.0).identifier, "e")

    def test_load_gates_only_heavy_and_reports_it(self):
        queued = [job("h", "heavy"), job("l", "light")]
        choice = pick_next(queued, [], self.limits, 9.0)
        self.assertEqual(choice.identifier, "l")
        self.assertEqual(choice.deferred_for_load, ["h"])
        alone = pick_next([job("h", "heavy")], [], self.limits, 9.0)
        self.assertIsNone(alone.identifier)
        self.assertEqual(alone.deferred_for_load, ["h"])

    def test_nothing_to_do(self):
        self.assertIsNone(pick_next([], [], self.limits, 0.0).identifier)


if __name__ == "__main__":
    unittest.main()
