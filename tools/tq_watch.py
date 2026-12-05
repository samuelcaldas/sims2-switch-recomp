"""`watch` (streaming monitor, one flushed line per event) and `status --line`."""
import os
import sys
import time
from dataclasses import dataclass
from typing import Callable

import tq_daemon
import tq_daemon_info
from tq_commands import EXIT_BY_VERDICT

NO_VALUE = "-"
EXIT_NOT_FINISHED = 3


@dataclass(frozen=True)
class WatchRequest:
    identifiers: list
    interval: float
    max_seconds: float
    daemon_alert: bool


@dataclass(frozen=True)
class WatchEnvironment:
    out: object
    sleep: Callable
    clock: Callable
    daemon_alerts: Callable


def observe(context, identifiers):
    """{id: (kind, state, verdict, reason)}; verdict is None until the result exists."""
    jobs = [context.store.load_job(name) for name in identifiers] if identifiers else context.store.list_jobs()
    return {job["id"]: observation(context, job) for job in jobs}


def observation(context, job):
    if not context.store.has_result(job["id"]):
        return (job["kind"], job["state"], None, None)
    result = context.store.load_result(job["id"])
    return (job["kind"], job["state"], result["verdict"], result["reason"])


def format_line(identifier, seen):
    kind, state, verdict, reason = seen
    return "%s %s %s verdict=%s reason=%s" % (kind, identifier, state, verdict or NO_VALUE, reason or NO_VALUE)


def exit_code(request, current):
    """0 all pass (or no named jobs), 1 any fail, 3 any not_run or still unfinished."""
    if not request.identifiers:
        return 0
    verdicts = [seen[2] for seen in current.values()]
    if None in verdicts:
        return EXIT_NOT_FINISHED
    if "fail" in verdicts:
        return EXIT_BY_VERDICT["fail"]
    return EXIT_NOT_FINISHED if "not_run" in verdicts else 0


def emit(out, line):
    out.write(line + "\n")
    out.flush()


def emit_changes(out, previous, current):
    for identifier, seen in current.items():
        if previous.get(identifier) != seen:
            emit(out, format_line(identifier, seen))


def emit_alerts(out, announced, alerts):
    """Print each alert once; an alert re-arms after it clears."""
    for line in [line for line in alerts if line not in announced]:
        emit(out, line)
    announced.intersection_update(alerts)
    announced.update(alerts)


def is_finished(request, current):
    return bool(request.identifiers) and all(seen[2] is not None for seen in current.values())


def _remaining_seconds(request, environment, started):
    if request.max_seconds is None:
        return None
    return request.max_seconds - (environment.clock() - started)


def _step_watch(context, request, environment, previous, remaining):
    environment.sleep(request.interval if remaining is None else min(request.interval, remaining))
    current = observe(context, request.identifiers)
    emit_changes(environment.out, previous, current)
    return current


def watch(context, request, environment):
    """Stream events until the named jobs end or `max_seconds` pass; return the process exit code."""
    previous = observe(context, request.identifiers)
    emit_changes(environment.out, {}, previous if request.identifiers else {})
    announced, started = set(), environment.clock()
    while True:
        if request.daemon_alert:
            emit_alerts(environment.out, announced, environment.daemon_alerts())
        remaining = _remaining_seconds(request, environment, started)
        if is_finished(request, previous) or (remaining is not None and remaining <= 0):
            return exit_code(request, previous)
        previous = _step_watch(context, request, environment, previous, remaining)


def daemon_word(pid, stale):
    if not pid:
        return "daemon down"
    return "daemon stale" if stale else "daemon up"


def live_alerts(context):
    pid = tq_daemon.running_pid(context)
    if not pid:
        return ["DAEMON DOWN"]
    return ["DAEMON STALE"] if tq_daemon_info.daemon_state(context, pid)["daemon_stale"] else []


def real_environment(context):
    return WatchEnvironment(sys.stdout, time.sleep, time.monotonic, lambda: live_alerts(context))


def status_line(context, pid, word=None):
    """One human line for a statusLine or hook: daemon state, running, queued, load."""
    jobs = context.store.list_jobs()
    count = lambda state: sum(1 for job in jobs if job["state"] == state)
    word = word or daemon_word(pid, tq_daemon_info.daemon_state(context, pid)["daemon_stale"])
    return "tq: %s | running %d | queued %d | load %.2f" % (word, count("running"), count("queued"), os.getloadavg()[0])
