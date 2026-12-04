"""Daemon process management: single-instance lock, pid file, background start."""
import contextlib
import fcntl
import os
import subprocess
import sys
import threading
import time
from pathlib import Path

from tq_errors import DaemonError
from tq_worker import Worker, install_stop_signals

START_WAIT_SECONDS = 15
TQ_SCRIPT = Path(__file__).resolve().parent / "tq.py"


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
    pid_path(context).write_text(str(os.getpid()))
    try:
        yield
    finally:
        pid_path(context).unlink(missing_ok=True)
        handle.close()


def serve_forever(context):
    """Run the worker in the foreground until SIGTERM or SIGINT."""
    context.ensure_config_file()
    with hold_daemon_lock(context):
        should_stop = install_stop_signals(threading.Event())
        Worker(context).serve(should_stop)


def spawn(context):
    environment = dict(os.environ, TQ_ROOT=str(context.store.root), TQ_MAIN_CHECKOUT=str(context.main))
    log = open(context.store.root / "logs" / "daemon.log", "a")
    subprocess.Popen([sys.executable, str(TQ_SCRIPT), "daemon"], stdin=subprocess.DEVNULL, stdout=log,
                     stderr=log, start_new_session=True, env=environment)
    log.close()


def ensure_daemon(context):
    """Start the worker in the background unless it already runs (idempotent)."""
    context.ensure_config_file()
    pid = running_pid(context)
    if pid:
        return {"daemon": "running", "pid": pid}
    spawn(context)
    deadline = time.monotonic() + START_WAIT_SECONDS
    while time.monotonic() < deadline:
        pid = running_pid(context)
        if pid:
            return {"daemon": "started", "pid": pid}
        time.sleep(0.2)
    raise DaemonError("worker did not start; see %s" % (context.store.root / "logs" / "daemon.log"))
