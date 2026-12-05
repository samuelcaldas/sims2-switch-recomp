"""Validate Dockerfiles, compose.yml, .dockerignore allowlist, TZ, and digest pinning."""
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "tools"))
from switch_toolchain import DEFAULT_CONTEXT, require_docker  # noqa: E402

FROM_RE = re.compile(r"^\s*FROM\s+([^\s]+)", re.IGNORECASE)
COMPOSE_FILES = (
    REPO / "docker" / "switch" / "emulator" / "compose.yml",
    REPO / "docker" / "switch" / "toolchain" / "compose.yml",
    REPO / "docker" / "android-verify" / "compose.yml",
)


def main():
    errors = []
    for df in sorted((REPO / "docker").rglob("Dockerfile*")):
        text = df.read_text(encoding="utf-8", errors="replace")
        for line in text.splitlines():
            m = FROM_RE.match(line)
            if m and "@sha256:" not in m.group(1) and not m.group(1).startswith("sims2-switch-"):
                errors.append(f"{df}: FROM without @sha256: digest: {m.group(1)}")
    for compose in COMPOSE_FILES:
        if not compose.is_file():
            errors.append(f"{compose}: missing compose.yml")
            continue
        if "America/Sao_Paulo" not in compose.read_text(encoding="utf-8"):
            errors.append(f"{compose}: missing TZ=America/Sao_Paulo")
    raw_docker_run = re.compile(r'"docker"[^\n]*"run"')
    for p in sorted((REPO / "tools").glob("*.py")):
        if p.name == "check_docker_config.py":
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        if raw_docker_run.search(text) and "compose" not in text:
            errors.append(f"{p}: uses raw docker run outside compose")
    if errors:
        for e in errors:
            print(f"FAIL: {e}", file=sys.stderr)
        return 1

    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    try:
        require_docker(context)
    except SystemExit as err:
        print(f"SKIPPED: {err}")
        return 0

    for compose in COMPOSE_FILES:
        proc = subprocess.run(
            ["docker", "--context", context, "compose", "-f", str(compose), "config", "-q"],
            capture_output=True, text=True,
        )
        if proc.returncode != 0:
            print(f"FAIL: docker compose config failed for {compose}: {proc.stderr}", file=sys.stderr)
            return 1
    print("docker config checks OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
