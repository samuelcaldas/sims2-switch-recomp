#!/usr/bin/env python3
"""Run Linux-compatible Android verification checks inside sims2-android-verify:latest."""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_IMAGE = "sims2-android-verify:latest"
DEFAULT_CONTEXT = "docker-dev"

LINUX_CHECKS = (
    "tools/check_zig_build.py",
    "tools/check_guest_mem_routing.py",
    "tools/check_platform_guards.py",
)
WINDOWS_ONLY_CHECKS = (
    ("tools/check_memory_metadata.py", "Windows-only (clang.exe + ctypes.windll)"),
    ("tools/check_vm_host_pages.py", "Windows-only (clang.exe + ctypes.windll)"),
    ("tools/check_signal_chain.py", "Windows-only (clang.exe + ctypes.windll)"),
)


def last_line_for(proc: subprocess.CompletedProcess) -> str:
    """Last line of the stream that carries the verdict: stderr on failure, stdout on success."""
    failed = proc.returncode != 0
    preferred, fallback = (proc.stderr, proc.stdout) if failed else (proc.stdout, proc.stderr)
    lines = preferred.strip().splitlines() or fallback.strip().splitlines() or [""]
    return lines[-1]


def run_check_in_container(
    docker_bin: str,
    context: str,
    image: str,
    repo_root: Path,
    out_dir: Path,
    check_rel: str,
) -> dict[str, object]:
    compose = repo_root / "docker" / "android-verify" / "compose.yml"
    cmd = [
        docker_bin, "--context", context, "compose", "-f", str(compose),
        "run", "--rm", "--no-deps",
        "-v", f"{repo_root}:/repo:ro",
        "-v", f"{out_dir}:/out",
        "-w", "/repo",
        "android-verify",
        "python3", check_rel,
    ]
    env = dict(os.environ, SIMS2_UID=str(os.getuid()), SIMS2_GID=str(os.getgid()))
    proc = subprocess.run(cmd, capture_output=True, text=True, env=env)
    status = "PASS" if proc.returncode == 0 else "FAIL"
    reason = last_line_for(proc)
    return {
        "check": check_rel,
        "status": status,
        "exit_code": proc.returncode,
        "reason": reason[:200],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=ROOT)
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    parser.add_argument("--context", default=os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT))
    parser.add_argument("--docker-bin", default=os.environ.get("SIMS2_DOCKER_BIN", "docker"))
    args = parser.parse_args(argv)

    results: list[dict[str, object]] = []
    with tempfile.TemporaryDirectory() as tmp_out:
        out_dir = Path(tmp_out)
        for check_rel in LINUX_CHECKS:
            results.append(run_check_in_container(
                args.docker_bin, args.context, args.image, args.repo, out_dir, check_rel,
            ))

    for check_rel, reason in WINDOWS_ONLY_CHECKS:
        results.append({
            "check": check_rel,
            "status": "SKIPPED",
            "exit_code": None,
            "reason": reason,
        })

    print(json.dumps({"image": args.image, "context": args.context, "results": results}, indent=2))
    return 1 if any(r["status"] == "FAIL" for r in results) else 0


if __name__ == "__main__":
    raise SystemExit(main())
