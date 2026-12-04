import io
from support import TempCase, unittest
import tq_watch
from tq_commands import submit_job
from tq_context import make_context
from tq_errors import UnknownJob


def finish(context, identifier, verdict, reason="ok"):
    job = context.store.load_job(identifier)
    job["state"] = "done"
    context.store.save_job(job)
    context.store.save_result({"id": identifier, "kind": job["kind"], "verdict": verdict, "reason": reason})


class FakeTime:
    def __init__(self, on_sleep=None):
        self.now, self.on_sleep, self.sleeps = 0.0, on_sleep, 0

    def clock(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds
        self.sleeps += 1
        if self.on_sleep:
            self.on_sleep(self.sleeps)


class WatchTest(TempCase):
    def setUp(self):
        super().setUp()
        self.context = make_context(self.main, self.root, {})
        self.out = io.StringIO()
        self.alerts = []

    def submit(self):
        return submit_job(self.context, "check", str(self.main), {"script": "check_ok.py"}, no_cache=True)["id"]

    def run_watch(self, identifiers, on_sleep=None, max_seconds=None, daemon_alert=True):
        fake = FakeTime(on_sleep)
        request = tq_watch.WatchRequest(identifiers, 10.0, max_seconds, daemon_alert)
        environment = tq_watch.WatchEnvironment(self.out, fake.sleep, fake.clock, lambda: list(self.alerts))
        return tq_watch.watch(self.context, request, environment)

    def lines(self):
        return self.out.getvalue().splitlines()

    def test_named_job_exits_zero_on_pass_and_prints_transitions(self):
        identifier = self.submit()
        code = self.run_watch([identifier], lambda step: finish(self.context, identifier, "pass", "exit-0"))
        self.assertEqual(code, 0)
        self.assertEqual(self.lines(), ["check %s queued verdict=- reason=-" % identifier,
                                        "check %s done verdict=pass reason=exit-0" % identifier])

    def test_exit_codes_fail_beats_not_run_and_timeout_is_three(self):
        first, second = self.submit(), self.submit()
        def end(step):
            finish(self.context, first, "not_run", "skipped")
            finish(self.context, second, "fail", "exit-1")
        self.assertEqual(self.run_watch([first, second], end), 1)
        third = self.submit()
        self.assertEqual(self.run_watch([third], max_seconds=25), 3)

    def test_not_run_exits_three(self):
        identifier = self.submit()
        self.assertEqual(self.run_watch([identifier], lambda step: finish(self.context, identifier, "not_run", "x")), 3)

    def test_without_ids_history_is_silent_and_new_events_stream(self):
        old = self.submit()
        finish(self.context, old, "pass")
        created = []
        def act(step):
            if step == 1:
                created.append(self.submit())
            if step == 2:
                finish(self.context, created[0], "fail", "exit-1")
        self.assertEqual(self.run_watch([], act, max_seconds=35), 0)
        self.assertEqual(self.lines(), ["check %s queued verdict=- reason=-" % created[0],
                                        "check %s done verdict=fail reason=exit-1" % created[0]])

    def test_unknown_id_is_rejected(self):
        with self.assertRaises(UnknownJob):
            self.run_watch(["nope"])

    def test_daemon_alert_once_per_condition_and_rearms(self):
        def flap(step):
            self.alerts = {1: ["DAEMON DOWN"], 2: ["DAEMON DOWN"], 4: ["DAEMON DOWN"]}.get(step, [])
        self.run_watch([], flap, max_seconds=45)
        self.assertEqual(self.lines(), ["DAEMON DOWN", "DAEMON DOWN"])

    def test_alerts_can_be_disabled(self):
        self.alerts = ["DAEMON STALE"]
        self.run_watch([], max_seconds=20, daemon_alert=False)
        self.assertEqual(self.lines(), [])


class StatusLineTest(TempCase):
    def test_line_formats(self):
        context = make_context(self.main, self.root, {})
        submit_job(context, "check", str(self.main), {"script": "check_ok.py"})
        line = tq_watch.status_line(context, None, "daemon up")
        self.assertRegex(line, r"^tq: daemon up \| running 0 \| queued 1 \| load \d+\.\d\d$")
        self.assertTrue(tq_watch.status_line(context, None, "daemon down").startswith("tq: daemon down |"))

    def test_daemon_word(self):
        self.assertEqual(tq_watch.daemon_word(None, False), "daemon down")
        self.assertEqual(tq_watch.daemon_word(5, True), "daemon stale")
        self.assertEqual(tq_watch.daemon_word(5, False), "daemon up")


if __name__ == "__main__":
    unittest.main()
