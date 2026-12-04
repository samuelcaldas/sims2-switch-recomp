"""Build the GLES renderer probe with the Switch toolchain."""
import os

from build_switch import REPO_ROOT, build
from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker


def main():
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    try:
        require_docker(context)
    except SystemExit as error:
        print(f"SKIPPED: {error}")
        return
    output = REPO_ROOT / "build/switch/gles"
    image = build(context, DEFAULT_IMAGE, output, "render", "sims2_switch_gles")
    with image.open("rb") as stream:
        stream.seek(0x10)
        if stream.read(4) != b"NRO0":
            raise SystemExit("renderer probe is not an NRO")
    print("Switch GLES NRO built")


if __name__ == "__main__":
    main()
