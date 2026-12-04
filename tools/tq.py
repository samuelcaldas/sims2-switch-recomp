#!/usr/bin/env python3
"""Test queue CLI: submit slow jobs (builds, emulator, checks) to one worker and read pre-processed
results. See docs/sot/test-queue.md. Every command prints one JSON document on stdout (except `logs`)."""
import json
import os
import sys
from pathlib import Path

sys.dont_write_bytecode = True  # a sandboxed client may only write under TQ_ROOT
sys.path.insert(0, str(Path(__file__).resolve().parent))

import tq_commands as commands
import tq_print_config
import tq_service
import tq_watch
from tq_cli_parser import build_parser
from tq_context import context_from_environment
from tq_daemon import ensure_daemon, running_pid, serve_forever
from tq_errors import DaemonError, InvalidInput, TqError, UnknownJob
from tq_install import install_local
from tq_paths import current_worktree

EXIT_INVALID = 2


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
    return emit(install_local(current_worktree(Path.cwd()), arguments.force, arguments.cli))


def run_ensure_daemon(context, arguments):
    document = ensure_daemon(context)
    if document.get("stale"):
        print("tq: WARNING the running daemon uses stale code (%s). Jobs may stall. Stop it with "
              "`kill %d` (running jobs are cancelled) and start a fresh one." % (document["source"], document["pid"]),
              file=sys.stderr)
    return emit(document)


def run_watch(context, arguments):
    request = tq_watch.WatchRequest(arguments.ids, arguments.interval, arguments.max_seconds, arguments.daemon_alert)
    return tq_watch.watch(context, request, tq_watch.real_environment(context))


def run_status(context, arguments):
    pid = running_pid(context)
    if arguments.line:
        print(tq_watch.status_line(context, pid))
        return 0
    return emit(commands.status_document(context, arguments.id, pid))


def run_install_service(context, arguments):
    document = tq_service.install_service(context, Path.home(), arguments.write, arguments.force)
    if not arguments.write:
        print(tq_service.printable(document), end="")
        return 0
    return emit({key: document[key] for key in ("path", "status", "commands")})


def run_print_config(context, arguments):
    print(tq_print_config.render(context, arguments.cli), end="")
    return 0


def run_daemon(context, arguments):
    serve_forever(context)
    return 0


HANDLERS = {
    "ensure-daemon": run_ensure_daemon,
    "daemon": run_daemon, "submit": run_submit, "wait": run_wait, "result": run_result, "logs": run_logs,
    "status": run_status, "watch": run_watch,
    "list": lambda context, arguments: emit(commands.list_jobs(context, arguments.state, arguments.limit)),
    "cancel": lambda context, arguments: emit(commands.cancel_job(context, arguments.id)),
    "prune": lambda context, arguments: emit(commands.prune(context, arguments.days)),
    "install-local": run_install, "install-service": run_install_service,
    "print-config": run_print_config,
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
