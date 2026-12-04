"""Argument parser of tools/tq.py."""
import argparse

import tq_commands as commands

DESCRIPTION = "Test queue CLI: submit slow jobs to one worker and read pre-processed results (docs/sot/test-queue.md)."


def build_parser():
    parser = argparse.ArgumentParser(description=DESCRIPTION)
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
    status = sub.add_parser("status")
    status.add_argument("id", nargs="?")
    status.add_argument("--line", action="store_true", help="one human line for a statusLine or hook")
    watch = sub.add_parser("watch", help="stream one line per event (for Monitor or a terminal)")
    watch.add_argument("ids", nargs="*", metavar="ID")
    watch.add_argument("--interval", type=float, default=10.0)
    watch.add_argument("--max-seconds", type=float)
    watch.add_argument("--daemon-alert", action=argparse.BooleanOptionalAction, default=True)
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
    install.add_argument("--cli", default="all", choices=("claude", "codex", "agy", "all"))
    sub.add_parser("print-config", help="print the owner-side settings for one CLI (writes nothing)").add_argument(
        "--cli", required=True, choices=("claude", "codex", "agy"))
    service = sub.add_parser("install-service", help="print (or --write) the systemd user unit")
    service.add_argument("--write", action="store_true")
    service.add_argument("--force", action="store_true")
    return parser
