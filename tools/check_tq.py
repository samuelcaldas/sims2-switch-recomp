"""Check the test queue: unit tests plus an end-to-end smoke test with a real daemon subprocess.

The Docker-gated emulator smoke prints a SKIPPED line (with the reason) when Docker, the NRO or the
keys alias are unavailable; it is never silent. Keys come from the owner's build/queue/config.json or
env TQ_KEYS_DIR, never from this repository.
"""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

import switch_toolchain  # noqa: E402
import tq_smoke_cli  # noqa: E402
from tq_paths import main_checkout  # noqa: E402

TQ = [sys.executable, str(TOOLS / "tq.py")]
EMULATOR_NRO = "build/switch/gles/sims2_switch_gles.nro"
EMULATOR_MARKER = "SIMS2_SWITCH_GLES_FRAME_OK"
DEAD_PID = 2 ** 22 - 5


class SmokeFailure(AssertionError):
    pass


def expect(condition, message):
    if not condition:
        raise SmokeFailure(message)


def tq(environment, *arguments):
    done = subprocess.run(TQ + list(arguments), cwd=ROOT, env=environment, capture_output=True, text=True)
    try:
        return done.returncode, json.loads(done.stdout)
    except json.JSONDecodeError:
        raise SmokeFailure("non-JSON output from tq %s: %r %r" % (arguments[0], done.stdout[-200:], done.stderr[-200:]))


def queue_environment(directory):
    # TQ_MAIN_CHECKOUT: the smoke daemon must run this tree's code, not the main checkout's older tq.py.
    return dict(os.environ, TQ_ROOT=str(directory), TQ_MAX_LOAD="1000", TQ_MAIN_CHECKOUT=str(ROOT))


def stop_daemon(environment, pid):
    os.kill(pid, signal.SIGTERM)
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline and daemon_alive(pid):
        time.sleep(0.2)
    expect(not daemon_alive(pid), "daemon did not stop on SIGTERM")


def daemon_alive(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:  # the daemon is gone
        return False
    return True


def run_unit_tests():
    done = subprocess.run([sys.executable, "-W", "error::ResourceWarning", "-m", "unittest", "discover",
                           "-s", str(TOOLS / "tq_tests")], cwd=ROOT, capture_output=True, text=True)
    expect(done.returncode == 0, "unit tests failed: " + " | ".join(done.stderr.splitlines()[-6:]))


def smoke_basic(environment):
    code, started = tq(environment, "ensure-daemon")
    expect(code == 0 and started["daemon"] in ("started", "running"), "ensure-daemon: %r" % started)
    try:
        check = ("submit", "check", "--arg", "script=check_page_pool.py", "--wait", "120")
        code, result = tq(environment, *check)
        expect((code, result["verdict"], result["exit_code"]) == (0, "pass", 0), "check job: %r" % result)
        code, again = tq(environment, "submit", "check", "--arg", "script=check_page_pool.py")
        expect(code == 0 and again["cached"] is True and again["state"] == "done", "not cached: %r" % again)
        code, docs = tq(environment, "submit", "docs_check", "--wait", "120")
        expect((code, docs["verdict"]) == (0, "pass"), "docs_check: %r" % docs)
        smoke_emulator(environment)
    finally:
        stop_daemon(environment, tq(environment, "status")[1]["daemon"])


def smoke_cancel(environment):
    code, accepted = tq(environment, "submit", "check", "--arg", "script=check_page_pool.py")
    expect(accepted["state"] == "queued", "expected queued: %r" % accepted)
    code, cancelled = tq(environment, "cancel", accepted["id"])
    expect(cancelled["state"] == "cancelled", "cancel: %r" % cancelled)
    code, result = tq(environment, "result", accepted["id"])
    expect((code, result["reason"]) == (3, "cancelled"), "cancelled result: %r" % result)


def smoke_recovery(environment, directory):
    code, accepted = tq(environment, "submit", "check", "--arg", "script=check_page_pool.py")
    job_file = Path(directory) / "jobs" / (accepted["id"] + ".json")
    job = json.loads(job_file.read_text())
    job.update(state="running", pid=DEAD_PID, started_epoch=time.time())
    job_file.write_text(json.dumps(job))
    tq(environment, "ensure-daemon")
    try:
        code, result = tq(environment, "wait", accepted["id"], "--timeout", "60")
        expect((code, result["verdict"], result["reason"]) == (1, "fail", "worker-restarted"), "recovery: %r" % result)
    finally:
        stop_daemon(environment, tq(environment, "status")[1]["daemon"])


def smoke_cli_files(base):
    work, home = Path(base) / "cli-repo", Path(base) / "cli-home"
    work.mkdir()
    home.mkdir()
    tq_smoke_cli.smoke_cli_commands(expect, work, home, dict(os.environ, TQ_ROOT=str(work / "queue")))
    print("cli commands OK (install-local --cli, print-config, install-service print only)")


def emulator_skip_reason(directory):
    try:
        switch_toolchain.require_docker(os.environ.get("SIMS2_DOCKER_CONTEXT", switch_toolchain.DEFAULT_CONTEXT))
    except SystemExit as error:
        return "docker unreachable: %s" % error
    if not (ROOT / EMULATOR_NRO).is_file():
        return "%s not built in this worktree" % EMULATOR_NRO
    owner = main_checkout(ROOT) / "build" / "queue" / "config.json"
    if owner.is_file():
        shutil.copy(owner, Path(directory) / "config.json")
    if not os.environ.get("TQ_KEYS_DIR") and not owner.is_file():
        return "no keys alias: set TQ_KEYS_DIR or keys.default in build/queue/config.json"
    return None


def smoke_emulator(environment):
    directory = environment["TQ_ROOT"]
    reason = emulator_skip_reason(directory)
    if reason:
        print("SKIPPED (emulator smoke): " + reason)
        return
    arguments = ("--arg", "nro=" + EMULATOR_NRO, "--arg", "marker=" + EMULATOR_MARKER, "--arg", "timeout=300")
    code, result = tq(environment, "submit", "emulator", *arguments, "--wait", "900")
    expect((code, result["verdict"]) == (0, "pass"), "emulator smoke: %s %s" % (result["verdict"], result["reason"]))
    print("emulator smoke OK (EMULATOR-ONLY): " + result["summary"]["milestones"]["last"])


def main():
    run_unit_tests()
    with tempfile.TemporaryDirectory() as base:
        for name, step in (("basic", lambda env, d: smoke_basic(env)), ("cancel", lambda env, d: smoke_cancel(env)),
                           ("recovery", smoke_recovery)):
            directory = Path(base) / name
            step(queue_environment(directory), directory)
        smoke_cli_files(base)
    print("test queue OK")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        sys.exit("FAIL: %s" % error)
