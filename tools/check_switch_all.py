"""Run every Switch-related check and print a PASS/FAIL/SKIPPED table.

Docker-dependent checks are reported as SKIPPED (with the reason) when the Docker context is
unusable; they are never omitted and never counted as passed. Exit status is non-zero if any
check fails, or if any check is skipped and --require-all is given.
"""
import argparse
import os
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))

import switch_toolchain  # noqa: E402

PATTERNS = (
    "check_switch_*.py", "check_platform_*.py", "check_guest_mem*.py", "check_page_pool.py",
    "check_tq*.py", "check_determinism.py", "check_docker_config.py", "check_audio_compose.py",
    "check_m3_tone.py", "check_analyze_pcm.py", "check_ncat_inbox.py",
    "check_android_verify.py", "check_run_android_verify.py", "check_prepare_worktree.py",
)
SELF_NAME = "check_switch_all.py"
DOCKER_CHECKS = frozenset({
    "check_switch_gles_compile.py", "check_switch_nro.py", "check_switch_swkbd_compile.py",
    "check_docker_config.py", "check_android_verify.py", "check_audio_compose.py",
})
GUARDS_SCRIPT = "check_platform_guards.py"
BASE_BRANCH = "main"
NO_BASE_NOTE = "identity checks NOT run; not verified (no git merge-base with main)"
SKIP_MARKER = "SKIPPED"
PASS, FAIL, SKIPPED = "PASS", "FAIL", "SKIPPED"
TAIL_LINES = 5


@dataclass(frozen=True)
class Check:
    path: Path
    needs_docker: bool = False
    arguments: tuple = ()
    note: str = ""


@dataclass(frozen=True)
class Result:
    name: str
    status: str
    detail: str


def merge_base():
    """Return `git merge-base HEAD main`, or None when it cannot be determined."""
    try:
        result = subprocess.run(["git", "merge-base", "HEAD", BASE_BRANCH], cwd=TOOLS,
                                capture_output=True, text=True)
    except FileNotFoundError:
        return None
    if result.returncode != 0:
        return None
    return result.stdout.strip() or None


def make_check(path, base):
    needs_docker = path.name in DOCKER_CHECKS
    if path.name != GUARDS_SCRIPT:
        return Check(path, needs_docker)
    if base:
        return Check(path, needs_docker, ("--base", base))
    return Check(path, needs_docker, note=NO_BASE_NOTE)


def discover_checks(base=None):
    """Return the sorted Switch-related check scripts, excluding this aggregate."""
    paths = {path for pattern in PATTERNS for path in TOOLS.glob(pattern)}
    paths.discard(TOOLS / SELF_NAME)
    return [make_check(path, base) for path in sorted(paths)]


def docker_unavailable_reason():
    """Return None when the Docker context works, else the reason it does not."""
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", switch_toolchain.DEFAULT_CONTEXT)
    try:
        switch_toolchain.require_docker(context)
    except SystemExit as error:
        return str(error)
    return None


def summarize(output, status):
    lines = [line.strip() for line in output.splitlines() if line.strip()]
    noted = [line for line in lines if SKIP_MARKER in line]
    if noted:
        return noted[-1]
    return " | ".join(lines[-TAIL_LINES:] if status == FAIL else lines[-1:])


def run_check(check):
    command = [sys.executable, str(check.path), *check.arguments]
    completed = subprocess.run(command, capture_output=True, text=True)
    status = PASS if completed.returncode == 0 else FAIL
    if check.needs_docker and status == PASS and completed.stdout.startswith("SKIPPED:"):
        status = SKIPPED
    detail = summarize(completed.stdout + completed.stderr, status)
    return Result(check.path.name, status, " | ".join(filter(None, (detail, check.note))))


def run_checks(checks, docker_reason=None):
    """Run each check; Docker-dependent ones are SKIPPED when `docker_reason` is set."""
    results = []
    for check in checks:
        if check.needs_docker and docker_reason:
            results.append(Result(check.path.name, SKIPPED, "needs Docker: " + docker_reason))
            continue
        results.append(run_check(check))
    return results


def exit_code(results, require_all):
    if any(result.status == FAIL for result in results):
        return 1
    skipped = any(result.status == SKIPPED for result in results)
    return 1 if (skipped and require_all) else 0


def format_table(results):
    width = max([len(result.name) for result in results] + [len("check")])
    rows = ["%-*s  %-7s  %s" % (width, result.name, result.status, result.detail)
            for result in results]
    return "\n".join(rows)


def count(results, status):
    return sum(1 for result in results if result.status == status)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--require-all", action="store_true",
                        help="exit non-zero if any check was skipped")
    arguments = parser.parse_args(argv)
    results = run_checks(discover_checks(merge_base()), docker_unavailable_reason())
    print(format_table(results))
    print("passed=%d failed=%d skipped=%d" % (count(results, PASS), count(results, FAIL),
                                              count(results, SKIPPED)))
    return exit_code(results, arguments.require_all)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
