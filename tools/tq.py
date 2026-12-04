#!/usr/bin/env python3
"""Test queue CLI: submit slow jobs (builds, emulator, checks) to one worker and read pre-processed
results. See docs/sot/test-queue.md. Every command prints one JSON document on stdout (except `logs`)."""
import argparse
import json
import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True  # a sandboxed client may only write under TQ_ROOT
sys.path.insert(0, str(Path(__file__).resolve().parent))

import tq_commands as commands
from tq_context import context_from_environment
from tq_daemon import ensure_daemon, running_pid, serve_forever
from tq_errors import DaemonError, InvalidInput, TqError, UnknownJob
from tq_install import install_local
from tq_paths import current_worktree

EXIT_INVALID = 2


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("ensure-daemon")
    sub.add_parser("daemon")
    submit = sub.add_parser("submit")
    submit.add_argument("kind")
    submit.add_argument("--worktree")
    submit.add_argument("--arg", action="append", default=[], metavar="KEY=VALUE")
    submit.add_argument("--priority", type=int, default=0)
    submit.add_argument("--no-cache", action="store_true")
    submit.add_argument("--wait", type=float, metavar="SECONDS")
    wait = sub.add_parser("wait")
    wait.add_argument("id")
    wait.add_argument("--timeout", type=float)
    sub.add_parser("status").add_argument("id", nargs="?")
    listing = sub.add_parser("list")
    listing.add_argument("--state")
    listing.add_argument("--limit", type=int, default=20)
    sub.add_parser("result").add_argument("id")
    logs = sub.add_parser("logs")
    logs.add_argument("id")
    logs.add_argument("--tail", type=int, default=commands.DEFAULT_TAIL)
    sub.add_parser("cancel").add_argument("id")
    sub.add_parser("prune").add_argument("--days", type=int, default=14)
    install = sub.add_parser("install-local")
    install.add_argument("--force", action="store_true")
    return parser


def emit(document, code=0):
    print(json.dumps(document, indent=1, sort_keys=True))
    return code


def run_submit(context, arguments):
    worktree = arguments.worktree or str(current_worktree(Path.cwd()))
    accepted = commands.submit_job(context, arguments.kind, worktree, commands.parse_arguments(arguments.arg),
                                   arguments.priority, arguments.no_cache)
    if not running_pid(context) and accepted["state"] == "queued":
        print("tq: worker not running; start it with: python3 tools/tq.py ensure-daemon", file=sys.stderr)
    if arguments.wait is None:
        return emit(accepted)
    document = commands.wait_for_job(context, accepted["id"], arguments.wait)
    return emit(document, commands.result_exit_code(document))


def run_wait(context, arguments):
    document = commands.wait_for_job(context, arguments.id, arguments.timeout)
    return emit(document, commands.result_exit_code(document))


def run_result(context, arguments):
    document = commands.stored_result(context, arguments.id)
    return emit(document, commands.result_exit_code(document))


def run_logs(context, arguments):
    sys.stdout.write(commands.log_tail(context, arguments.id, arguments.tail))
    return 0


def run_install(context, arguments):
    return emit(install_local(current_worktree(Path.cwd()), arguments.force))


def run_ensure_daemon(context, arguments):
    document = ensure_daemon(context)
    if document.get("stale"):
        print("tq: WARNING the running daemon uses stale code (%s). Jobs may stall. Stop it with "
              "`kill %d` (running jobs are cancelled) and start a fresh one." % (document["source"], document["pid"]),
              file=sys.stderr)
    return emit(document)


def run_daemon(context, arguments):
    serve_forever(context)
    return 0


HANDLERS = {
    "ensure-daemon": run_ensure_daemon,
    "daemon": run_daemon, "submit": run_submit, "wait": run_wait, "result": run_result, "logs": run_logs,
    "status": lambda context, arguments: emit(commands.status_document(context, arguments.id,
                                                                       running_pid(context))),
    "list": lambda context, arguments: emit(commands.list_jobs(context, arguments.state, arguments.limit)),
    "cancel": lambda context, arguments: emit(commands.cancel_job(context, arguments.id)),
    "prune": lambda context, arguments: emit(commands.prune(context, arguments.days)),
    "install-local": run_install,
}


def main(argv):
    arguments = build_parser().parse_args(argv)
    try:
        return HANDLERS[arguments.command](context_from_environment(os.environ, Path.cwd()), arguments)
    except (InvalidInput, UnknownJob, DaemonError, TqError) as error:
        print("tq: %s" % error, file=sys.stderr)
        return emit({"error": str(error), "type": type(error).__name__}, EXIT_INVALID)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
