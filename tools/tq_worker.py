"""The worker: schedules queued jobs onto threads, recovers orphans, stops cleanly."""
import os
import signal
import subprocess
import threading
import time
import traceback

import tq_execute
from tq_context import Context
from tq_scheduler import Limits, pick_next

POLL_SECONDS = 0.5
STOP_JOIN_SECONDS = 60
DOCKER_PROBE_SECONDS = 60


def docker_probe_for(context):
    """Callable returning None when `docker info` works on the configured context, else the reason."""
    def probe():
        try:
            done = subprocess.run(["docker", "--context", context.settings.docker_context, "info"],
                                  capture_output=True, text=True, timeout=DOCKER_PROBE_SECONDS)
        except FileNotFoundError:
            return "docker CLI not found"
        except subprocess.TimeoutExpired:
            return "docker info timed out"
        return None if done.returncode == 0 else (done.stderr.strip().splitlines() or ["docker info failed"])[-1]
    return probe


def limits_of(settings):
    return Limits(settings.heavy, settings.emulator, settings.light, settings.allow_overlap, settings.max_load)


def finish_job(context, job, result):
    """Store the result, cache it when allowed, mark the job done or cancelled."""
    context.store.save_result(result)
    if tq_execute.is_cacheable(result, job):
        context.store.cache_store(result["cache_key"], job["id"])
    with context.store.lock():
        stored = context.store.load_job(job["id"])
        stored["state"] = "cancelled" if result["reason"] == "cancelled" else "done"
        context.store.save_job(stored)


def is_group_leader(pid):
    try:
        return os.getpgid(pid) == pid
    except ProcessLookupError:  # no such process: nothing to kill
        return False


def kill_orphan(pid):
    """Kill the leftover process group of a job, only when `pid` still leads its own group."""
    if pid and is_group_leader(pid):
        os.killpg(pid, signal.SIGKILL)


def failure_result(job, reason, summary=None):
    """A `fail` result document for a job that did not complete normally."""
    return {"id": job["id"], "kind": job["kind"], "verdict": "fail", "exit_code": None,
            "reason": reason, "started": tq_execute.iso(job.get("started_epoch", time.time())),
            "seconds": 0.0, "queued_seconds": 0.0, "worktree": job["worktree"], "git": {},
            "inputs": {}, "cached": False, "cache_key": "", "summary": summary or {},
            "log": "build/queue/logs/%s.log" % job["id"]}


def recover_orphans(context):
    """Jobs left `running` by a dead worker become fail/worker-restarted."""
    with context.store.lock():
        running = [job for job in context.store.list_jobs() if job["state"] == "running"]
    for job in running:
        kill_orphan(job.get("pid"))
        finish_job(context, job, failure_result(job, "worker-restarted"))


class Worker:
    def __init__(self, context: Context, probe=None, load_source=None):
        self.context = context
        self.probe = probe or docker_probe_for(context)
        self.load_source = load_source or (lambda: os.getloadavg()[0])
        self.threads, self.deferred_since = {}, {}

    def run_job(self, identifier, load_wait_seconds=0.0):
        """Execute a job synchronously (marks it running first)."""
        with self.context.store.lock():
            job = self.context.store.load_job(identifier)
            job.update(state="running", started_epoch=time.time())
            self.context.store.save_job(job)
        finish_job(self.context, job, self.execute_or_fail(job, load_wait_seconds))

    def execute_or_fail(self, job, load_wait_seconds):
        """Architectural boundary of a job thread: any bug becomes fail/internal-error, never a stuck job."""
        try:
            return tq_execute.execute(self.context, job, self.probe, load_wait_seconds)
        except Exception as error:  # noqa: BLE001 - recorded in the result and traceback printed, not swallowed
            traceback.print_exc()
            return failure_result(job, "internal-error", {"error": "%s: %s" % (type(error).__name__, error)})

    def running_documents(self):
        return [self.context.store.load_job(name) for name in list(self.threads)]

    def reap(self):
        for name in [name for name, thread in self.threads.items() if not thread.is_alive()]:
            del self.threads[name]

    def start(self, identifier, waited):
        thread = threading.Thread(target=self.run_job, args=(identifier, waited), daemon=True)
        self.threads[identifier] = thread
        thread.start()

    def tick(self):
        """Start at most one eligible job; return its id or None."""
        self.reap()
        with self.context.store.lock():
            queued = [job for job in self.context.store.list_jobs() if job["state"] == "queued"]
            pick = pick_next(queued, self.running_documents(), limits_of(self.context.settings),
                             self.load_source())
            self.remember_deferred(pick.deferred_for_load)
            if pick.identifier is None:
                return None
            self.mark_running(pick.identifier)
        waited = time.monotonic() - self.deferred_since.pop(pick.identifier, time.monotonic())
        self.start(pick.identifier, waited)
        return pick.identifier

    def mark_running(self, identifier):
        job = self.context.store.load_job(identifier)
        job.update(state="running", started_epoch=time.time())
        self.context.store.save_job(job)

    def remember_deferred(self, identifiers):
        for identifier in identifiers:
            self.deferred_since.setdefault(identifier, time.monotonic())

    def cancel_running(self):
        for identifier in list(self.threads):
            (self.context.store.root / "tmp" / (identifier + ".cancel")).touch()

    def serve(self, should_stop):
        """Main loop until `should_stop()`; then cancel running jobs and wait for them."""
        recover_orphans(self.context)
        while not should_stop():
            while self.tick():
                pass
            time.sleep(POLL_SECONDS)
        self.cancel_running()
        for thread in list(self.threads.values()):
            thread.join(STOP_JOIN_SECONDS)


def install_stop_signals(event):
    for signum in (signal.SIGTERM, signal.SIGINT):
        signal.signal(signum, lambda *_: event.set())
    return event.is_set
