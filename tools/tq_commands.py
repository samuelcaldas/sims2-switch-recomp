"""CLI command implementations: each returns a JSON-serialisable document."""
import os
import time

import tq_cache
import tq_daemon_info
import tq_kinds
from tq_context import TOOLS_DIRECTORY
from tq_errors import InvalidInput, NotRunnable
from tq_paths import resolve_worktree

EXIT_BY_VERDICT = {"pass": 0, "fail": 1, "not_run": 3}
WAIT_POLL_SECONDS = 0.5
DEFAULT_TAIL = 80


def result_exit_code(document):
    return EXIT_BY_VERDICT.get(document.get("verdict"), 3)


def new_job(context, kind, worktree, arguments, priority):
    identifier = context.store.new_job_id()
    return {"id": identifier, "kind": kind, "args": arguments, "worktree": str(worktree),
            "priority": priority, "resource": tq_kinds.REGISTRY[kind].resource, "state": "queued",
            "submitted_epoch": time.time()}


def cache_hit(context, kind, arguments, worktree):
    git = tq_cache.git_block(worktree)
    inputs = tq_kinds.cache_inputs(kind, arguments, worktree, context.config)
    versions = tq_cache.load_versions(TOOLS_DIRECTORY)
    key = tq_cache.cache_key(kind, arguments, git, inputs, versions)
    if kind == "emulator":
        try:
            tq_kinds.build_invocation(kind, arguments, worktree, context.config, "cache-preflight")
        except NotRunnable:
            return key, None
    return key, (context.store.cache_lookup(key) if tq_kinds.is_cacheable(kind, arguments) else None)


def store_cached(context, job, original):
    result = dict(original, id=job["id"], cached=True, queued_seconds=0.0, cached_from=original["id"])
    job["state"] = "done"
    context.store.save_result(result)
    context.store.save_job(job)
    return {"id": job["id"], "state": "done", "cached": True}


def submit_job(context, kind, worktree_text, raw_arguments, priority=0, no_cache=False):
    """Validate and enqueue a job (or answer from the cache)."""
    worktree = resolve_worktree(context.main, worktree_text)
    arguments = tq_kinds.normalize_args(kind, raw_arguments, worktree, context.config)
    job = new_job(context, kind, worktree, arguments, priority)
    original = None if no_cache else cache_hit(context, kind, arguments, worktree)[1]
    if original:
        return store_cached(context, job, original)
    context.store.save_job(job)
    return {"id": job["id"], "state": "queued", "cached": False}


def pending_document(identifier, state, reason):
    return {"id": identifier, "state": state, "verdict": "not_run", "reason": reason}


def wait_for_job(context, identifier, timeout=None):
    """Block until the result exists (or `timeout` seconds pass) and return the document."""
    context.store.load_job(identifier)
    deadline = None if timeout is None else time.monotonic() + timeout
    while not context.store.has_result(identifier):
        if deadline is not None and time.monotonic() >= deadline:
            return pending_document(identifier, context.store.load_job(identifier)["state"], "wait-timeout")
        time.sleep(WAIT_POLL_SECONDS)
    return context.store.load_result(identifier)


def stored_result(context, identifier):
    job = context.store.load_job(identifier)
    if context.store.has_result(identifier):
        return context.store.load_result(identifier)
    return pending_document(identifier, job["state"], "not-finished")


def cancel_job(context, identifier):
    """Cancel a queued job, or ask the worker to terminate a running one."""
    with context.store.lock():
        job = context.store.load_job(identifier)
        if job["state"] == "queued":
            return cancel_queued(context, job)
    if job["state"] == "running":
        (context.store.root / "tmp" / (identifier + ".cancel")).touch()
        return {"id": identifier, "state": "cancelling"}
    return {"id": identifier, "state": job["state"]}


def cancel_queued(context, job):
    job["state"] = "cancelled"
    context.store.save_job(job)
    context.store.save_result({
        "id": job["id"], "kind": job["kind"], "verdict": "not_run", "reason": "cancelled",
        "exit_code": None, "worktree": job["worktree"], "cached": False, "summary": {}, "inputs": {},
        "git": {}, "cache_key": "", "seconds": 0.0, "queued_seconds": 0.0, "started": None, "log": None})
    return {"id": job["id"], "state": "cancelled"}


def job_summary(context, job):
    document = {"id": job["id"], "kind": job["kind"], "state": job["state"], "args": job["args"]}
    if context.store.has_result(job["id"]):
        result = context.store.load_result(job["id"])
        document.update(verdict=result["verdict"], reason=result["reason"])
    return document


def list_jobs(context, state=None, limit=20):
    jobs = [job for job in context.store.list_jobs() if state in (None, job["state"])]
    return {"jobs": [job_summary(context, job) for job in jobs[:limit]]}


def status_document(context, identifier, daemon_pid):
    if identifier:
        return job_summary(context, context.store.load_job(identifier))
    jobs = context.store.list_jobs()
    counts = {}
    for job in jobs:
        counts[job["state"]] = counts.get(job["state"], 0) + 1
    return {"daemon": daemon_pid, **tq_daemon_info.daemon_state(context, daemon_pid), "load": round(os.getloadavg()[0], 2), "counts": counts,
            "running": [job_summary(context, job) for job in jobs if job["state"] == "running"],
            "queued": [job_summary(context, job) for job in jobs if job["state"] == "queued"]}


def log_tail(context, identifier, count):
    context.store.load_job(identifier)
    path = context.store.root / "logs" / (identifier + ".log")
    if not path.is_file():
        return ""
    return "".join(path.read_text(errors="replace").splitlines(keepends=True)[-count:])


def prune(context, days):
    return {"removed": context.store.prune(days)}


def parse_arguments(pairs):
    """`KEY=VALUE` strings to a dict; duplicates and missing `=` are rejected."""
    arguments = {}
    for pair in pairs or []:
        key, separator, value = pair.partition("=")
        if not separator or not key:
            raise InvalidInput("--arg expects KEY=VALUE, got %r" % pair)
        if key in arguments:
            raise InvalidInput("duplicate --arg %s" % key)
        arguments[key] = value
    return arguments
