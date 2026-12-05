import json
import os
import signal
import sys
import time
from support import TempCase, unittest
from tq_context import make_context
from tq_commands import submit_job, cancel_job, wait_for_job, result_exit_code
from tq_worker import Worker, recover_orphans
from tq_errors import InvalidInput
from unittest import mock
import tq_execute

SLEEP_SCRIPT = """import os, subprocess, sys, time
child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])
open(os.environ.get("TQ_TEST_PIDFILE", "/dev/null"), "w").write(str(child.pid))
time.sleep(60)
"""

FAKE_EMULATOR = """import sys
arguments = sys.argv[1:]
log = arguments[arguments.index("--log") + 1]
open(log, "w").write("SIMS2_SWITCH_BOOT_OK\\nSIMS2_SWITCH_HEARTBEAT 1\\nSIMS2_SWITCH_GLES_FRAME_OK 0xabc\\n")
print("runner argv", arguments)
print("marker found")
"""


class WorkerCase(TempCase):
    def setUp(self):
        super().setUp()
        (self.main / "tools" / "check_sleep.py").write_text(SLEEP_SCRIPT)
        (self.main / "tools" / "run_switch_emulator.py").write_text(FAKE_EMULATOR)
        (self.main / "build" / "g").mkdir(parents=True)
        (self.main / "build" / "g" / "a.nro").write_bytes(b"NRO")
        self.keys = self.base / "secret-keys-dir"
        self.keys.mkdir()
        (self.keys / "prod.keys").write_text("SENTINEL_KEY_CONTENT_9f3a")
        self.docker_reason = None
        self.context = make_context(self.main, self.root, {"TQ_KEYS_DIR": str(self.keys)})
        self.worker = Worker(self.context, probe=lambda: self.docker_reason)

    def run_to_end(self, kind, arguments=None, **options):
        accepted = submit_job(self.context, kind, str(self.main), arguments or {}, **options)
        if accepted["state"] == "queued":
            self.worker.run_job(accepted["id"])
        return accepted, self.context.store.load_result(accepted["id"])


class JobExecutionTest(WorkerCase):
    def test_missing_zip_is_reported_before_docker_probe(self):
        sdmc = self.base / "sdmc"
        sdmc.mkdir()
        (sdmc / "sims2.ini").write_text("[game]\ndata=zip\n")
        self.context.config.document["sdmc"] = {"game": str(sdmc)}
        self.docker_reason = "daemon down"
        _, result = self.run_to_end("emulator", {"nro": "build/g/a.nro", "sdmc": "game"})
        self.assertEqual((result["verdict"], result["reason"]), ("not_run", "zip-missing"))

    def test_missing_zip_cannot_be_hidden_by_cached_result(self):
        sdmc = self.base / "sdmc"
        sdmc.mkdir()
        (sdmc / "sims2.ini").write_text("[game]\ndata=zip\n")
        self.context.config.document["sdmc"] = {"game": str(sdmc)}
        with mock.patch.object(self.context.store, "cache_lookup") as lookup:
            accepted = submit_job(self.context, "emulator", str(self.main),
                                  {"nro": "build/g/a.nro", "sdmc": "game", "cache": "1"})
        self.assertEqual(accepted["state"], "queued")
        lookup.assert_not_called()

    def test_pass_and_fail_verdicts_and_exit_codes(self):
        _, ok = self.run_to_end("check", {"script": "check_ok.py"})
        self.assertEqual((ok["verdict"], ok["exit_code"]), ("pass", 0))
        self.assertEqual(result_exit_code(ok), 0)
        _, bad = self.run_to_end("check", {"script": "check_bad.py"})
        self.assertEqual((bad["verdict"], bad["exit_code"]), ("fail", 1))
        self.assertIn("boom", bad["summary"]["tail"][-1])
        self.assertEqual(result_exit_code(bad), 1)
        self.assertEqual(set(bad["git"]), {"head", "tree", "dirty", "diff_sha256"})

    def test_second_identical_submit_is_cached_and_no_cache_bypasses(self):
        self.run_to_end("check", {"script": "check_ok.py"})
        second = submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"})
        self.assertEqual((second["state"], second["cached"]), ("done", True))
        self.assertTrue(self.context.store.load_result(second["id"])["cached"])
        third = submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"}, no_cache=True)
        self.assertEqual((third["state"], third["cached"]), ("queued", False))

    def test_dirty_change_invalidates_cache(self):
        self.run_to_end("check", {"script": "check_ok.py"})
        (self.main / "tools" / "check_ok.py").write_text("print('v2')\n")
        again = submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"})
        self.assertEqual(again["state"], "queued")

    def test_timeout_kills_the_whole_process_group(self):
        pidfile = self.base / "child.pid"
        os.environ["TQ_TEST_PIDFILE"] = str(pidfile)
        self.addCleanup(os.environ.pop, "TQ_TEST_PIDFILE", None)
        started = time.monotonic()
        _, result = self.run_to_end("check", {"script": "check_sleep.py", "timeout": "2"})
        self.assertLess(time.monotonic() - started, 30)
        self.assertEqual((result["verdict"], result["reason"]), ("fail", "timeout"))
        time.sleep(0.5)
        with self.assertRaises(ProcessLookupError):
            os.kill(int(pidfile.read_text()), 0)

    def test_timeout_result_is_not_cached(self):
        self.run_to_end("check", {"script": "check_sleep.py", "timeout": "1"})
        again = submit_job(self.context, "check", str(self.main), {"script": "check_sleep.py", "timeout": "1"})
        self.assertEqual(again["state"], "queued")

    def test_docker_unreachable_is_not_run_and_never_cached(self):
        self.docker_reason = "daemon down"
        _, result = self.run_to_end("build_nro", {"source": "src", "target": "t", "output": "build/o"})
        self.assertEqual((result["verdict"], result["reason"]), ("not_run", "docker-unreachable"))
        self.assertEqual(result_exit_code(result), 3)
        again = submit_job(self.context, "build_nro", str(self.main),
                           {"source": "src", "target": "t", "output": "build/o"})
        self.assertEqual(again["state"], "queued")

    def test_cancel_queued_job(self):
        accepted = submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"}, no_cache=True)
        cancelled = cancel_job(self.context, accepted["id"])
        self.assertEqual(cancelled["state"], "cancelled")
        result = self.context.store.load_result(accepted["id"])
        self.assertEqual((result["verdict"], result["reason"]), ("not_run", "cancelled"))

    def test_wait_times_out_with_exit_3(self):
        accepted = submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"}, no_cache=True)
        document = wait_for_job(self.context, accepted["id"], timeout=0.6)
        self.assertEqual(result_exit_code(document), 3)
        self.assertEqual(document["reason"], "wait-timeout")

    def test_submit_rejects_bad_worktree_and_kind(self):
        with self.assertRaises(InvalidInput):
            submit_job(self.context, "check", str(self.base), {"script": "check_ok.py"})
        with self.assertRaises(InvalidInput):
            submit_job(self.context, "rm", str(self.main), {})


class RecoveryTest(WorkerCase):
    def test_dead_running_job_becomes_worker_restarted(self):
        accepted = submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"}, no_cache=True)
        job = self.context.store.load_job(accepted["id"])
        job.update(state="running", pid=2 ** 22 - 3, started_epoch=time.time())
        self.context.store.save_job(job)
        recover_orphans(self.context)
        result = self.context.store.load_result(accepted["id"])
        self.assertEqual((result["verdict"], result["reason"]), ("fail", "worker-restarted"))
        self.assertEqual(self.context.store.load_job(accepted["id"])["state"], "done")


class EmulatorSecurityTest(WorkerCase):
    def test_key_path_and_contents_never_reach_results_or_logs(self):
        _, result = self.run_to_end("emulator", {"nro": "build/g/a.nro", "timeout": "30",
                                                 "marker": "SIMS2_SWITCH_BOOT_OK"})
        self.assertEqual(result["verdict"], "pass")
        summary = result["summary"]
        self.assertTrue(summary["marker_found"])
        self.assertEqual(summary["milestones"]["checksums"], ["SIMS2_SWITCH_GLES_FRAME_OK 0xabc"])
        self.assertEqual(result["inputs"]["nro_sha256"], __import__("hashlib").sha256(b"NRO").hexdigest())
        blob = ""
        for path in self.root.rglob("*"):
            if path.is_file() and path.name != "prod.keys":
                blob += path.read_text(errors="replace")
        self.assertNotIn(str(self.keys), blob)
        self.assertNotIn("SENTINEL_KEY_CONTENT_9f3a", blob)
        self.assertIn("keys:default", blob)

    def test_emulator_not_cached_unless_asked(self):
        self.run_to_end("emulator", {"nro": "build/g/a.nro", "timeout": "30"})
        again = submit_job(self.context, "emulator", str(self.main), {"nro": "build/g/a.nro", "timeout": "30"})
        self.assertEqual(again["state"], "queued")
        self.run_to_end("emulator", {"nro": "build/g/a.nro", "timeout": "30", "cache": "1"})
        cached = submit_job(self.context, "emulator", str(self.main),
                            {"nro": "build/g/a.nro", "timeout": "30", "cache": "1"})
        self.assertEqual(cached["state"], "done")

    def test_missing_keys_is_not_run(self):
        context = make_context(self.main, self.base / "q2", {})
        worker = Worker(context, probe=lambda: None)
        accepted = submit_job(context, "emulator", str(self.main), {"nro": "build/g/a.nro"})
        worker.run_job(accepted["id"])
        result = context.store.load_result(accepted["id"])
        self.assertEqual((result["verdict"], result["reason"]), ("not_run", "keys-not-configured"))


if __name__ == "__main__":
    unittest.main()


class InternalErrorTest(WorkerCase):
    def test_exception_in_a_job_becomes_fail_internal_error_and_is_never_cached(self):
        accepted = submit_job(self.context, "docs_check", str(self.main), {})
        with mock.patch.object(tq_execute, "execute", side_effect=RuntimeError("git diff failed")):
            self.worker.run_job(accepted["id"])
        result = self.context.store.load_result(accepted["id"])
        self.assertEqual((result["verdict"], result["reason"]), ("fail", "internal-error"))
        self.assertIn("git diff failed", result["summary"]["error"])
        self.assertEqual(self.context.store.load_job(accepted["id"])["state"], "done")
        again = submit_job(self.context, "docs_check", str(self.main), {})
        self.assertFalse(again["cached"])
