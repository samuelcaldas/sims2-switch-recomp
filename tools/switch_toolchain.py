"""Helpers and verifier for the pinned Nintendo Switch (devkitPro) toolchain image."""
import argparse
import os
import subprocess
import sys

REQUIRED_PACKAGES = ("libnx", "switch-mesa", "devkitA64")
OPTIONAL_PACKAGES = ("clang",)
DEFAULT_CONTEXT = "docker-dev"
DEFAULT_IMAGE = "sims2-switch-toolchain"


def parse_packages(text):
    """Map package name to version from `dkp-pacman -Q` output lines."""
    packages = {}
    for line in text.splitlines():
        fields = line.split()
        if len(fields) == 2:
            packages[fields[0]] = fields[1]
    return packages


def missing_required(packages):
    """Return the sorted required package names absent from `packages`."""
    return sorted(name for name in REQUIRED_PACKAGES if name not in packages)


def require_docker(context):
    """Exit with a clear message unless `docker --context <context> info` succeeds."""
    try:
        result = subprocess.run(["docker", "--context", context, "info"],
                                capture_output=True, text=True)
    except FileNotFoundError:
        raise SystemExit("docker CLI not found; install Docker to use context '%s'" % context)
    if result.returncode != 0:
        raise SystemExit("docker context '%s' is not usable: %s"
                         % (context, result.stderr.strip()))


def installed_packages(context, image):
    compose = Path(__file__).resolve().parent.parent / "docker" / "switch" / "toolchain" / "compose.yml"
    result = subprocess.run(["docker", "--context", context, "compose", "-f", str(compose),
                             "run", "--rm", "--no-deps", "toolchain",
                             "dkp-pacman", "-Q"], capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit("dkp-pacman -Q failed in image '%s': %s" % (image, result.stderr.strip()))
    return parse_packages(result.stdout)


def verify(context, image):
    require_docker(context)
    packages = installed_packages(context, image)
    for name in REQUIRED_PACKAGES + OPTIONAL_PACKAGES:
        print("%-12s %s" % (name, packages.get(name, "MISSING")))
    missing = missing_required(packages)
    if missing:
        raise SystemExit("missing required packages: " + ", ".join(missing))
    print("switch toolchain OK")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true", help="check packages in the image")
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    arguments = parser.parse_args(argv)
    if not arguments.verify:
        parser.error("nothing to do; pass --verify")
    verify(os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT), arguments.image)


if __name__ == "__main__":
    main(sys.argv[1:])
