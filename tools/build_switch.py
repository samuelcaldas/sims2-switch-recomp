"""Build a Switch NRO inside the pinned devkitPro toolchain image."""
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


TOOLCHAIN_COMPOSE = REPO_ROOT / "docker" / "switch" / "toolchain" / "compose.yml"


def docker_command(context, image, output, source="src", target="sims2"):
    """Return the docker compose run argv: repo read-only at /src, output read-write at /out."""
    make = ["make", "-j4"] if source == "render" else ["make"]
    return ["docker", "--context", context, "compose", "-f", str(TOOLCHAIN_COMPOSE),
            "run", "--rm", "--no-deps",
            "-v", "%s:%s:ro" % (REPO_ROOT, CONTAINER_SOURCE),
            "-v", "%s:%s" % (output, CONTAINER_OUTPUT),
            "-w", CONTAINER_WORKDIR, "toolchain", *make, "OUTPUT_DIR=" + CONTAINER_OUTPUT,
            "SOURCE_DIR=" + source, "TARGET=" + target]


def build(context, image, output, source="src", target="sims2"):
    """Validate Docker, then build `<target>.nro` from `source` into `output`; return its path."""
    require_docker(context)
    output = Path(output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    if source == "render":
        prepare_renderer(output)
    env = dict(os.environ, SIMS2_UID=str(os.getuid()), SIMS2_GID=str(os.getgid()))
    result = subprocess.run(docker_command(context, image, output, source, target), env=env)
    if result.returncode != 0:
        raise SystemExit("switch build failed (exit %d)" % result.returncode)
    return output / (target + ".nro")


def prepare_renderer(output):
    """Prepare the pinned translator and embed the renderer's shared shaders."""
    import build_android
    from prepare_dependencies import prepare

    prepare("mojoshader")
    build_android.RENDER_GEN = output
    build_android.render_builtins()


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", default=str(REPO_ROOT / DEFAULT_OUTPUT))
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    parser.add_argument("--source", default="src", help="path relative to switch/")
    parser.add_argument("--target", default="sims2")
    arguments = parser.parse_args(argv)
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    print(build(context, arguments.image, arguments.output,
                arguments.source, arguments.target))


if __name__ == "__main__":
    main(sys.argv[1:])
