"""Daemon process management: single-instance lock, pid file, background start."""
import contextlib
import fcntl
import os
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

import tq_daemon_info
from tq_errors import DaemonError
from tq_worker import Worker, install_stop_signals

START_WAIT_SECONDS = 15
RUNNING_SCRIPT = Path(__file__).resolve().parent / "tq.py"
OUTSIDE_SANDBOX_HINT = ("start it outside the sandbox: use the systemd user unit "
                        "(python3 tools/tq.py install-service) or run `nohup python3 tools/tq.py daemon &` "
                        "from a normal terminal")


def lock_path(context):
    return context.store.root / "daemon.lock"


def pid_path(context):
    return context.store.root / "daemon.pid"


def running_pid(context):
    """The worker's pid when the daemon lock is held by a live process, else None."""
    with open(lock_path(context), "a") as handle:
        try:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return read_pid(context)
        fcntl.flock(handle, fcntl.LOCK_UN)
    return None


def read_pid(context):
    try:
        return int(pid_path(context).read_text())
    except (FileNotFoundError, ValueError):
        return None


@contextlib.contextmanager
def hold_daemon_lock(context):
    handle = open(lock_path(context), "a")
    try:
        fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        handle.close()
        raise DaemonError("another worker already runs for %s" % context.store.root)
    tq_daemon_info.record_source(context, RUNNING_SCRIPT)
    pid_path(context).write_text(str(os.getpid()))
    try:
        yield
    finally:
        pid_path(context).unlink(missing_ok=True)
        tq_daemon_info.forget_source(context)
        handle.close()


def serve_forever(context):
    """Run the worker in the foreground until SIGTERM or SIGINT."""
    context.ensure_config_file()
    with hold_daemon_lock(context):
        should_stop = install_stop_signals(threading.Event())
        Worker(context).serve(should_stop)


def daemon_script(context):
    """The main checkout's tq.py: a daemon must never run from a worktree that may be deleted."""
    script = context.main / "tools" / "tq.py"
    if not script.is_file():
        raise DaemonError("cannot start the worker: %s does not exist" % script)
    return script


def spawn(context):
    environment = dict(os.environ, TQ_ROOT=str(context.store.root), TQ_MAIN_CHECKOUT=str(context.main))
    command = [sys.executable, str(daemon_script(context)), "daemon"]
    try:
        with open(context.store.root / "logs" / "daemon.log", "a") as log:
            subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                             start_new_session=True, env=environment, cwd=context.main)
    except OSError as error:
        raise DaemonError("cannot start the worker (%s); %s" % (error, OUTSIDE_SANDBOX_HINT))


def started_document(context, state, pid):
    document = {"daemon": state, "pid": pid, "source": tq_daemon_info.daemon_source(context, pid)}
    if tq_daemon_info.daemon_state(context, pid)["daemon_stale"]:
        document["stale"] = True
    return document


def stop_pid(pid):
    """Send SIGTERM to pid and wait briefly for exit."""
    try:
        os.kill(pid, signal.SIGTERM)
    except OSError:
        return
    deadline = time.monotonic() + 2.0
    while time.monotonic() < deadline:
        try:
            os.kill(pid, 0)
        except OSError:
            return
        time.sleep(0.05)


def queue_is_idle(context):
    """True when no jobs are running or queued."""
    return all(job["state"] not in ("running", "queued") for job in context.store.list_jobs())


def recover_orphaned_jobs(context):
    """Mark any leftover running jobs as failed (daemon-restart) on startup."""
    with context.store.lock():
        for job in context.store.list_jobs():
            if job.get("state") == "running":
                job["state"] = "done"
                job["verdict"] = "fail"
                job["reason"] = "daemon-restart"
                context.store.save_job(job)


def ensure_daemon(context):
    """Start the worker in the background unless it already runs (idempotent)."""
    context.ensure_config_file()
    pid = running_pid(context)
    state_label = "started"
    if pid:
        if tq_daemon_info.daemon_state(context, pid)["daemon_stale"]:
            with context.store.lock():
                if not queue_is_idle(context):
                    return started_document(context, "running", pid)
                stop_pid(pid)
            state_label = "restarted"
        else:
            return started_document(context, "running", pid)
    spawn(context)
    deadline = time.monotonic() + START_WAIT_SECONDS
    while time.monotonic() < deadline:
        pid = running_pid(context)
        if pid:
            return started_document(context, state_label, pid)
        time.sleep(0.2)
    raise DaemonError("worker did not start or is unreachable (see %s); %s"
                      % (context.store.root / "logs" / "daemon.log", OUTSIDE_SANDBOX_HINT))
