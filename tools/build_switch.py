"""Build the hello-world Switch NRO inside the pinned devkitPro toolchain image."""
import argparse
import os
import subprocess
import sys
from pathlib import Path

from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = "build/switch"
CONTAINER_SOURCE = "/src"
CONTAINER_OUTPUT = "/out"
CONTAINER_WORKDIR = CONTAINER_SOURCE + "/switch"


def docker_command(context, image, output):
    """Return the docker run argv: repo read-only at /src, output read-write at /out."""
    user = "%d:%d" % (os.getuid(), os.getgid())
    return ["docker", "--context", context, "run", "--rm", "-u", user,
            "-v", "%s:%s:ro" % (REPO_ROOT, CONTAINER_SOURCE),
            "-v", "%s:%s" % (output, CONTAINER_OUTPUT),
            "-w", CONTAINER_WORKDIR, image, "make", "OUTPUT_DIR=" + CONTAINER_OUTPUT]


def build(context, image, output):
    """Validate Docker, then build `sims2.nro` into `output`; return its path."""
    require_docker(context)
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(docker_command(context, image, output))
    if result.returncode != 0:
        raise SystemExit("switch build failed (exit %d)" % result.returncode)
    return output / "sims2.nro"


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", default=str(REPO_ROOT / DEFAULT_OUTPUT))
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    arguments = parser.parse_args(argv)
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    print(build(context, arguments.image, arguments.output))


if __name__ == "__main__":
    main(sys.argv[1:])
