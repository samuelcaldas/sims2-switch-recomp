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
REPO_ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))

import switch_toolchain  # noqa: E402

PATTERNS = (
    "check_switch_*.py", "check_platform_*.py", "check_guest_mem*.py", "check_page_pool.py",
    "check_tq*.py", "check_determinism.py", "check_docker_config.py", "check_audio_compose.py",
    "check_m3_tone.py", "check_analyze_pcm.py", "check_ncat_inbox.py",
    "check_android_verify.py", "check_run_android_verify.py", "check_prepare_worktree.py",
    "check_readcache_*.py", "check_emulator_*.py",
)
SELF_NAME = "check_switch_all.py"
DOCKER_CHECKS = frozenset({
    "check_switch_gles_compile.py", "check_switch_nro.py", "check_switch_swkbd_compile.py",
    "check_docker_config.py", "check_android_verify.py", "check_audio_compose.py",
})
# Checks that build into or read the shared build/switch tree (runtime/gen objects, the M3 link, the NRO).
# They run one at a time: in the parallel pool, check_switch_m3_sweep's compile-only rebuild prunes and
# rewrites build/switch/runtime/obj while check_switch_m3_link links it (undefined references), and the
# M3 link replaces build/switch/m3/sims2_m3.nro while check_switch_nro_icon reads it (no ASET section).
SHARED_BUILD_CHECKS = frozenset({
    "check_switch_m2_generated.py", "check_switch_m2_link.py", "check_switch_m3_generated.py",
    "check_switch_m3_link.py", "check_switch_m3_sweep.py", "check_switch_m3_zip.py",
    "check_switch_nro_icon.py", "check_switch_object_staleness.py", "check_switch_real_game_input.py",
    "check_switch_build_id.py", "check_hw_kit_ready.py",
})
GUARDS_SCRIPT = "check_platform_guards.py"
BASE_BRANCH = "main"
NO_BASE_NOTE = "identity checks NOT run; not verified (no git merge-base with main)"
SKIP_MARKER = "SKIPPED"
PASS, FAIL, SKIPPED = "PASS", "FAIL", "SKIPPED"
TAIL_LINES = 5
WORKTREE_SUBMODULES = ("reference/libnx", "reference/dlmalloc", "reference/mojoshader")
UNPREPARED_MSG = "worktree nao preparado: rode prepare_worktree.py"


def unprepared_worktree_reason(repo_root=REPO_ROOT):
    """Return an error message if required worktree dirs/submodules are missing, else None."""
    missing = []
    if not (repo_root / "build").is_dir():
        missing.append("build/")
    for sub in WORKTREE_SUBMODULES:
        path = repo_root / sub
        if not path.is_dir() or not any(path.iterdir()):
            missing.append(sub)
    if not missing:
        return None
    return "%s (faltando: %s)" % (UNPREPARED_MSG, ", ".join(missing))


@dataclass(frozen=True)
class Check:
    path: Path
    needs_docker: bool = False
    arguments: tuple = ()
    note: str = ""
    shared_build: bool = False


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
    shared = path.name in SHARED_BUILD_CHECKS
    if path.name != GUARDS_SCRIPT:
        return Check(path, needs_docker, shared_build=shared)
    if base:
        return Check(path, needs_docker, ("--base", base), shared_build=shared)
    return Check(path, needs_docker, note=NO_BASE_NOTE, shared_build=shared)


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


def filter_checks(checks, group=None):
    """Filter checks by group: 'fast' (non-Docker), 'slow' (Docker), or None (all)."""
    if group == "fast":
        return [c for c in checks if not c.needs_docker]
    if group == "slow":
        return [c for c in checks if c.needs_docker]
    return list(checks)


def run_checks(checks, docker_reason=None):
    """Run each check: independent non-Docker checks in parallel, shared-build checks one at a time,
    Docker ones last (SKIPPED when `docker_reason` is set)."""
    from concurrent.futures import ThreadPoolExecutor
    fast = [c for c in checks if not c.needs_docker and not c.shared_build]
    serial = [c for c in checks if not c.needs_docker and c.shared_build]
    slow = [c for c in checks if c.needs_docker]
    by_name = {}
    with ThreadPoolExecutor(max_workers=4) as pool:
        for check, res in zip(fast, pool.map(run_check, fast)):
            by_name[check.path.name] = res
    for check in serial:
        by_name[check.path.name] = run_check(check)
    for check in slow:
        if docker_reason:
            by_name[check.path.name] = Result(check.path.name, SKIPPED, "needs Docker: " + docker_reason)
        else:
            by_name[check.path.name] = run_check(check)
    return [by_name[c.path.name] for c in checks]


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
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--fast", action="store_true", help="run only fast (non-Docker) checks")
    group.add_argument("--slow", action="store_true", help="run only slow (Docker) checks")
    arguments = parser.parse_args(argv)
    unprepared = unprepared_worktree_reason()
    if unprepared:
        print(unprepared)
        return 1
    checks = discover_checks(merge_base())
    if arguments.fast:
        checks = filter_checks(checks, "fast")
    elif arguments.slow:
        checks = filter_checks(checks, "slow")
    reason = docker_unavailable_reason() if any(c.needs_docker for c in checks) else None
    results = run_checks(checks, reason)
    print(format_table(results))
    print("passed=%d failed=%d skipped=%d" % (count(results, PASS), count(results, FAIL),
                                              count(results, SKIPPED)))
    return exit_code(results, arguments.require_all)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
