import threading
import re
from support import TempCase, unittest
from tq_store import Store
from tq_errors import UnknownJob


class StoreTest(TempCase):
    def test_job_ids_have_the_documented_shape_and_are_unique(self):
        store = Store(self.root)
        ids = {store.new_job_id() for _ in range(50)}
        self.assertEqual(len(ids), 50)
        for job_id in ids:
            self.assertRegex(job_id, r"^\d{8}-\d{6}-[0-9a-f]{6}$")

    def test_atomic_write_leaves_no_temp_files(self):
        store = Store(self.root)
        store.save_job({"id": "a", "state": "queued"})
        self.assertEqual(store.load_job("a")["state"], "queued")
        self.assertEqual(list((self.root / "tmp").iterdir()), [])

    def test_unknown_job_raises(self):
        with self.assertRaises(UnknownJob):
            Store(self.root).load_job("nope")

    def test_job_id_path_traversal_is_unknown(self):
        with self.assertRaises(UnknownJob):
            Store(self.root).load_job("../config")

    def test_concurrent_locked_updates_do_not_lose_writes(self):
        store = Store(self.root)
        store.write_json(self.root / "counter.json", {"n": 0})

        def bump():
            for _ in range(20):
                with store.lock():
                    doc = store.read_json(self.root / "counter.json")
                    store.write_json(self.root / "counter.json", {"n": doc["n"] + 1})
        threads = [threading.Thread(target=bump) for _ in range(5)]
        [thread.start() for thread in threads]
        [thread.join() for thread in threads]
        self.assertEqual(store.read_json(self.root / "counter.json")["n"], 100)

    def test_cache_roundtrip_and_stale_pointer(self):
        store = Store(self.root)
        store.save_result({"id": "r1", "verdict": "pass"})
        store.cache_store("k" * 64, "r1")
        self.assertEqual(store.cache_lookup("k" * 64)["id"], "r1")
        self.assertIsNone(store.cache_lookup("z" * 64))
        store.cache_store("s" * 64, "gone")
        self.assertIsNone(store.cache_lookup("s" * 64))


if __name__ == "__main__":
    unittest.main()
