"""Execute one job end to end and produce its result document."""
import time
from datetime import datetime, timezone
from pathlib import Path

import tq_cache
import tq_kinds
from tq_context import TOOLS_DIRECTORY
from tq_errors import NotRunnable
from tq_parsers import Outcome, parse_outcome
from tq_runner import RunSpec, run_process

UNCACHED_REASONS = ("timeout", "worker-restarted", "cancelled", "internal-error")


def iso(epoch):
    return datetime.fromtimestamp(epoch, timezone.utc).astimezone().isoformat(timespec="seconds")


def base_result(job, git, started_epoch):
    return {"id": job["id"], "kind": job["kind"], "started": iso(started_epoch),
            "queued_seconds": round(started_epoch - job["submitted_epoch"], 1),
            "worktree": job["worktree"], "git": git, "cached": False,
            "log": "build/queue/logs/%s.log" % job["id"]}


def finish(result, outcome, started_monotonic, inputs):
    result.update(verdict=outcome.verdict, reason=outcome.reason, summary=outcome.summary,
                  seconds=round(time.monotonic() - started_monotonic, 1), inputs=inputs)
    result.setdefault("exit_code", None)
    return result


def not_run(reason, message=""):
    return Outcome("not_run", reason, {"detail": message} if message else {})


def run_invocation(context, job, invocation, cancel_flag):
    spec = RunSpec(invocation.argv, Path(job["worktree"]), context.store.root / "logs" / (job["id"] + ".log"),
                   tq_kinds.wall_limit(job["kind"], job["args"]), context.settings.log_max_bytes,
                   context.config.redactions(), cancel_flag)
    return run_process(spec, lambda pid: record_pid(context, job["id"], pid))


def record_pid(context, identifier, pid):
    with context.store.lock():
        job = context.store.load_job(identifier)
        job["pid"] = pid
        context.store.save_job(job)


def classify(job, run, invocation, log_path, start_ts=None):
    if run.reason == "cancelled":
        return not_run("cancelled")
    if run.reason == "timeout":
        return Outcome("fail", "timeout", {"limit_seconds": tq_kinds.wall_limit(job["kind"], job["args"])})
    extra = {**invocation.extra, **({"start_ts": start_ts} if start_ts is not None else {})}
    return parse_outcome(job["kind"], job, run.exit_code, log_path, extra)


def append_emulator_log(context, job, invocation, log_path):
    source = invocation.extra.get("emulator_log")
    if not source or not Path(source).is_file():
        return
    if job["args"].get("log", True):
        with open(log_path, "a") as stream:
            stream.write("--- emulator output ---\n")
            stream.write(redacted_text(Path(source), context.config.redactions()))


def redacted_text(path, redactions):
    text = path.read_text(errors="replace")
    for real, alias in redactions:
        text = text.replace(real, alias)
    return text


def remove_temporaries(invocation):
    for name in ("emulator_log", "undefined_report"):
        path = invocation.extra.get(name)
        if path and Path(path).is_file():
            Path(path).unlink()


def execute(context, job, probe, load_wait_seconds=0.0):
    """Run `job` and return its result document (not yet stored)."""
    started_epoch, started = time.time(), time.monotonic()
    worktree = Path(job["worktree"])
    git = tq_cache.git_block(worktree)
    result = base_result(job, git, started_epoch)
    config = context.config
    inputs = tq_kinds.cache_inputs(job["kind"], job["args"], worktree, config)
    result["cache_key"] = tq_cache.cache_key(job["kind"], job["args"], git, inputs,
                                             tq_cache.load_versions(TOOLS_DIRECTORY))
    try:
        outcome = run_checked(context, job, probe, result, started_epoch)
    except NotRunnable as error:
        outcome = not_run(error.reason, str(error))
    if job["kind"] in ("build_nro", "build_generated", "build_runtime"):
        outcome.summary["load_wait_seconds"] = round(load_wait_seconds, 1)
    return finish(result, outcome, started, inputs)


def _execute_invocation(context, job, invocation, result, start_ts):
    cancel_flag = context.store.root / "tmp" / (job["id"] + ".cancel")
    log_path = context.store.root / "logs" / (job["id"] + ".log")
    try:
        run = run_invocation(context, job, invocation, cancel_flag)
        result["exit_code"] = run.exit_code
        append_emulator_log(context, job, invocation, log_path)
        outcome = classify(job, run, invocation, log_path, start_ts=start_ts)
    finally:
        remove_temporaries(invocation)
    if run.truncated:
        outcome.summary["log_truncated"] = True
    shot = invocation.extra.get("screenshot")
    if shot:
        shot_path = Path(shot)
        if shot_path.is_file():
            outcome.summary["screenshot"] = str(shot_path)
            outcome.summary["screenshot_bytes"] = shot_path.stat().st_size
    return outcome


def run_checked(context, job, probe, result, start_ts=None):
    kind = tq_kinds.REGISTRY[job["kind"]]
    invocation = (tq_kinds.build_invocation(job["kind"], job["args"], job["worktree"], context.config, job["id"])
                  if job["kind"] == "emulator" else None)
    reason = probe() if kind.needs_docker else None
    if reason:
        return not_run("docker-unreachable", reason)
    if invocation is None:
        invocation = tq_kinds.build_invocation(job["kind"], job["args"], job["worktree"], context.config, job["id"])
    return _execute_invocation(context, job, invocation, result, start_ts)


def is_cacheable(result, job):
    if result["verdict"] != "pass" or result["reason"] in UNCACHED_REASONS:
        return False
    return tq_kinds.is_cacheable(job["kind"], job["args"])
