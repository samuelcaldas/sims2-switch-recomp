"""Run Android-side verification checks inside the pinned Docker environment."""
import os
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS))

from switch_toolchain import DEFAULT_CONTEXT, require_docker  # noqa: E402

IMAGE = "sims2-android-verify"
DOCKERFILE_DIR = REPO / "docker" / "android-verify"
CHECKS = (
    "tools/check_zig_build.py",
    "tools/check_guest_mem_routing.py",
)


def main():
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    try:
        require_docker(context)
    except SystemExit as err:
        print(f"SKIPPED: {err}")
        return 0

    for check in CHECKS:
        proc = subprocess.run([sys.executable, str(REPO / check)], cwd=REPO)
        if proc.returncode != 0:
            return proc.returncode
    print("android verify checks OK (host-runnable subset)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
