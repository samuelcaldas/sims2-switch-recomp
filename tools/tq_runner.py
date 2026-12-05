"""Run one process group with a wall limit, bounded redacted logging and group-wide termination."""
import os
import signal
import subprocess
import threading
import time
from dataclasses import dataclass
from pathlib import Path

POLL_SECONDS = 0.2
SIGNAL_STEPS = ((signal.SIGINT, 10.0), (signal.SIGTERM, 5.0))
TRUNCATION_NOTE = "[tq] log truncated at %d bytes\n"
STRIPPED_ENVIRONMENT = ("TQ_KEYS_DIR",)


@dataclass(frozen=True)
class RunSpec:
    argv: list
    cwd: Path
    log_path: Path
    wall_seconds: float
    max_log_bytes: int
    redactions: list
    cancel_flag: Path


@dataclass(frozen=True)
class RunResult:
    exit_code: int
    reason: str
    truncated: bool


class LogSink:
    """Writes lines to the log with secrets replaced by aliases, up to a byte limit."""

    def __init__(self, path, max_bytes, redactions):
        self.stream = open(path, "w")
        self.max_bytes, self.redactions = max_bytes, redactions
        self.written, self.truncated = 0, False

    def write(self, line):
        for real, replacement in self.redactions:
            line = line.replace(real, replacement)
        if self.written + len(line) > self.max_bytes:
            return self.mark_truncated()
        self.written += len(line)
        self.stream.write(line)
        self.stream.flush()

    def mark_truncated(self):
        if not self.truncated:
            self.stream.write(TRUNCATION_NOTE % self.max_bytes)
        self.truncated = True

    def close(self):
        self.stream.close()


def child_environment():
    environment = {key: value for key, value in os.environ.items() if key not in STRIPPED_ENVIRONMENT}
    environment["PYTHONUNBUFFERED"] = "1"
    return environment


def pump(stream, sink):
    for line in stream:
        sink.write(line)


def signal_group(group, signum):
    try:
        os.killpg(group, signum)
    except ProcessLookupError:  # the group has no members left: the expected end state
        return False
    return True


def terminate_group(process):
    """SIGINT (lets runners clean up containers), then SIGTERM, then SIGKILL; sweep stragglers."""
    for signum, grace in SIGNAL_STEPS:
        if not signal_group(process.pid, signum):
            return
        try:
            process.wait(grace)
            break
        except subprocess.TimeoutExpired:
            continue
    signal_group(process.pid, signal.SIGKILL)
    process.wait()


def stop_reason(spec, deadline):
    if spec.cancel_flag.exists():
        return "cancelled"
    return "timeout" if time.monotonic() > deadline else None


def _await_process_exit(process, spec):
    deadline, reason = time.monotonic() + spec.wall_seconds, ""
    while process.poll() is None and not reason:
        reason = stop_reason(spec, deadline) or ""
        time.sleep(POLL_SECONDS)
    if reason:
        terminate_group(process)
    process.wait()
    signal_group(process.pid, signal.SIGKILL)  # children that outlived the leader
    return reason


def run_process(spec, on_start):
    """Run `spec`; `on_start(pid)` records the process group id. Reason is '' on a normal exit."""
    sink = LogSink(spec.log_path, spec.max_log_bytes, spec.redactions)
    process = subprocess.Popen(spec.argv, cwd=spec.cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, errors="replace",
                               start_new_session=True, env=child_environment())
    on_start(process.pid)
    reader = threading.Thread(target=pump, args=(process.stdout, sink), daemon=True)
    reader.start()
    reason = _await_process_exit(process, spec)
    reader.join(5)
    process.stdout.close()
    sink.close()
    return RunResult(process.returncode, reason, sink.truncated)
