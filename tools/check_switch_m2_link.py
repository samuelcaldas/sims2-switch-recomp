#!/usr/bin/env python3
"""Link the full real generated object set with host-runtime stubs and gate the undefined symbols.

Fails when (1) switch/m2_undefined_symbols.txt is missing, (2) any undefined symbol of the linked ELF
starts with void_, sub_ or s2_, or (3) the undefined list differs from the committed SNAPSHOT. The
snapshot records what `nm -u` observed; it is not an allowlist of approved behaviour. Pass
--write-snapshot only to deliberately regenerate it (then review the diff).
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

from build_switch_generated import default_generated_dir, ensure_mountpoint, find_sources
from switch_toolchain import DEFAULT_CONTEXT, DEFAULT_IMAGE, require_docker

REPO_ROOT = Path(__file__).resolve().parent.parent
SNAPSHOT = REPO_ROOT / "switch/m2_undefined_symbols.txt"
GEN_DIR = REPO_ROOT / "build/switch/gen"
LINK_DIR = REPO_ROOT / "build/switch/m2link"
TARGET = "sims2_m2"
FORBIDDEN_PREFIXES = ("void_", "sub_", "s2_")
OVERFLOW_MARKERS = ("relocation truncated to fit", "veneer")
COMPILER_PATH = "/opt/devkitpro/devkitA64/bin:/usr/local/bin:/usr/bin:/bin"


def parse_undefined(nm_output):
    """Sorted unique symbol names from `nm -u` output (lines `U name` or bare `name`)."""
    names = {line.split()[-1] for line in nm_output.splitlines() if line.split()}
    return sorted(names)


def forbidden_symbols(names):
    """Names starting with a project prefix (generated or host-runtime symbols left unresolved)."""
    return [name for name in names if name.startswith(FORBIDDEN_PREFIXES)]


def read_snapshot(path):
    """Snapshot names, ignoring blank lines and `#` comments; fails fast when missing."""
    if not path.is_file():
        raise SystemExit("missing snapshot %s (create it deliberately with --write-snapshot)" % path)
    lines = (line.strip() for line in path.read_text().splitlines())
    return sorted(line for line in lines if line and not line.startswith("#"))


def snapshot_difference(observed, snapshot):
    """Return (added, removed): observed-but-not-snapshotted and snapshotted-but-not-observed."""
    return sorted(set(observed) - set(snapshot)), sorted(set(snapshot) - set(observed))


def overflow_lines(link_output):
    return [line for line in link_output.splitlines() if any(m in line for m in OVERFLOW_MARKERS)]


def run_unit_tests():
    sample = "                 U memcpy\n                 U svcBreak\n                 U memcpy\n"
    assert parse_undefined(sample) == ["memcpy", "svcBreak"]
    assert parse_undefined("") == []
    assert forbidden_symbols(["memcpy", "void_resolve", "sub_401000", "s2_x", "svcvoid_"]) == [
        "void_resolve", "sub_401000", "s2_x"]
    assert snapshot_difference(["a", "b"], ["b", "c"]) == (["a"], ["c"])
    assert snapshot_difference(["a"], ["a"]) == ([], [])
    assert overflow_lines("ok\nfoo relocation truncated to fit: X\nbar") == [
        "foo relocation truncated to fit: X"]
    print("unit tests OK")


def container_prefix(context, image, extra_mounts):
    user = "%d:%d" % (os.getuid(), os.getgid())
    mounts = ["-v", "%s:/src:ro" % REPO_ROOT, "-v", "%s:/out" % LINK_DIR]
    for host_path, container_path in extra_mounts:
        mounts += ["-v", "%s:%s:ro" % (host_path, container_path)]
    return ["docker", "--context", context, "run", "--rm", "-u", user,
            "-e", "PATH=" + COMPILER_PATH] + mounts


def link(context, image, generated_dir):
    """Run make FULL_LINK=1 in the toolchain image; return the combined make output."""
    prefix = container_prefix(context, image, [(generated_dir, "/src/generated"),
                                               (GEN_DIR / "obj", "/gen_obj")])
    command = prefix + ["-w", "/src/switch", image, "make", "OUTPUT_DIR=/out", "TARGET=" + TARGET,
                        "FULL_LINK=1", "GEN_OBJECT_DIR=/gen_obj"]
    done = subprocess.run(command, capture_output=True, text=True)
    output = done.stdout + done.stderr
    if done.returncode != 0:
        raise SystemExit("link failed (exit %d):\n%s" % (done.returncode, output[-6000:]))
    return output


def undefined_in_elf(context, image):
    command = container_prefix(context, image, []) + [image, "aarch64-none-elf-nm", "-u",
                                                      "/out/%s.elf" % TARGET]
    done = subprocess.run(command, capture_output=True, text=True)
    if done.returncode != 0:
        raise SystemExit("nm -u failed: " + done.stderr.strip())
    return parse_undefined(done.stdout)


def evaluate(observed, snapshot):
    """Return the list of failure messages for the observed undefined list."""
    problems = ["forbidden undefined symbol: " + name for name in forbidden_symbols(observed)]
    added, removed = snapshot_difference(observed, snapshot)
    problems += ["new undefined symbol not in snapshot: " + name for name in added]
    problems += ["snapshot symbol no longer undefined: " + name for name in removed]
    return problems


def write_snapshot(observed):
    header = ("# SNAPSHOT of `aarch64-none-elf-nm -u` for the M2 full link; not an allowlist.\n"
              "# Regenerate only deliberately: python3 tools/check_switch_m2_link.py --write-snapshot\n")
    SNAPSHOT.write_text(header + "\n".join(observed) + "\n")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write-snapshot", action="store_true")
    parser.add_argument("--image", default=DEFAULT_IMAGE)
    arguments = parser.parse_args(argv)
    run_unit_tests()
    snapshot = [] if arguments.write_snapshot else read_snapshot(SNAPSHOT)
    generated_dir = default_generated_dir().resolve()
    find_sources(generated_dir)
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    require_docker(context)
    ensure_mountpoint()
    if not (GEN_DIR / "obj").is_dir():
        raise SystemExit("no objects in %s; run tools/build_switch_generated.py --all first" % GEN_DIR)
    LINK_DIR.mkdir(parents=True, exist_ok=True)
    print("\n".join(overflow_lines(link(context, arguments.image, generated_dir))) or "no overflow/veneer lines")
    observed = undefined_in_elf(context, arguments.image)
    if arguments.write_snapshot:
        write_snapshot(observed)
        print("wrote %d symbols to %s" % (len(observed), SNAPSHOT))
    problems = evaluate(observed, snapshot) if not arguments.write_snapshot else forbidden_symbols(observed)
    for problem in problems:
        print("FAIL: " + str(problem), file=sys.stderr)
    print("switch m2 link " + ("FAILED" if problems else "OK"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
