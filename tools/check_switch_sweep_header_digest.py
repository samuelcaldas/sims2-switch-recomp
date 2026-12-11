#!/usr/bin/env python3
"""Host check: the Switch compile sweep's object cache key changes when a header in any of its include folders changes.

Purpose: build_switch_runtime.header_digest() is part of every object's cache key. A header folder that is on the
compiler's include path but missing from the digest lets the sweep serve a stale cached compile result: a fix in
switch/render/platform_seams.h kept returning the cached failure of the unfixed header (the second sweep took 1.2 s).
How: for every repo-relative -I directory of the host and render flags (generated build/ directories excluded, the
digest names the generated shader include itself) the check writes a probe header into a scratch tree, hashes the
tree with header_digest(), edits the probe and hashes again; a digest that did not change names an uncovered folder.
Args:    none
Env:     none
Output:  stdout; exit 0 on pass, 1 on fail (the uncovered folders are listed)
Example: python3 tools/check_switch_sweep_header_digest.py
"""
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_switch_runtime as R

PROBE = "digest_probe.h"


def include_directories():
    flags = R.HOST_FLAGS + R.RENDER_FLAGS
    directories = {flag[2:] for flag in flags if flag.startswith("-I") and not flag.startswith("-I/")}
    return sorted(name for name in directories if not name.startswith("build/"))


@contextmanager
def scratch_tree(directories):
    """A temporary repo root holding one probe header per include directory and the generated shader include."""
    saved = R.REPO_ROOT, R.GEN_DIR
    with tempfile.TemporaryDirectory() as name:
        root = Path(name)
        for directory in directories:
            (root / directory).mkdir(parents=True)
            (root / directory / PROBE).write_text("// probe 0\n")
        (root / "build/switch/gen").mkdir(parents=True)
        (root / "build/switch/gen/s2r_builtins.inc").write_text("// generated\n")
        R.REPO_ROOT, R.GEN_DIR = root, root / "build/switch/gen"
        try:
            yield root
        finally:
            R.REPO_ROOT, R.GEN_DIR = saved


def uncovered(directories):
    missing = []
    with scratch_tree(directories) as root:
        for directory in directories:
            before = R.header_digest()
            (root / directory / PROBE).write_text("// probe 1\n")
            missing += [directory] * (R.header_digest() == before)
            (root / directory / PROBE).write_text("// probe 0\n")
    return missing


def main():
    directories = include_directories()
    assert len(directories) >= 8, "the include directories were not read from the flags: %s" % directories
    missing = uncovered(directories)
    if missing:
        sys.exit("FAIL: header_digest() ignores a header change in %s (an edit there would reuse a stale cached "
                 "compile result)" % ", ".join(missing))
    print("OK: header_digest() covers all %d include directories of the sweep flags" % len(directories))


if __name__ == "__main__":
    main()
