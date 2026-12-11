#!/usr/bin/env python3
"""Host check: the Switch compile sweep's object cache key changes when a header in any of its include folders changes.

Purpose: build_switch_runtime.header_digest() is part of every object's cache key. A header folder that is on the
compiler's include path but missing from the digest lets the sweep serve a stale cached compile result: a fix in
switch/render/platform_seams.h kept returning the cached failure of the unfixed header (the second sweep took 1.2 s).
How, two parts. (1) For every repo-relative -I directory of the host and render flags (generated build/ directories
excluded, the digest names the generated shader include itself) the check writes a probe header into a scratch tree,
hashes the tree with header_digest(), edits the probe and hashes again; a digest that did not change names an
uncovered folder. (2) A textual scan of the quoted #include lines of every runtime source, followed through the files
it finds (every #if branch taken), lists the repo files a source can include; each must be one of digest_paths(), so
an .inc fragment or a patched third-party source included by a runtime source cannot be edited without a recompile.
Args:    none
Env:     none
Output:  stdout; exit 0 on pass, 1 on fail (the uncovered folders and files are listed)
Example: python3 tools/check_switch_sweep_header_digest.py
"""
import re
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_switch_runtime as R

PROBE = "digest_probe.h"
QUOTED_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)


def include_directories():
    flags = R.HOST_FLAGS + R.RENDER_FLAGS
    directories = {flag[2:] for flag in flags if flag.startswith("-I") and not flag.startswith("-I/")}
    return sorted(name for name in directories if not name.startswith("build/"))


@contextmanager
def scratch_tree(directories):
    """A temporary repo root holding one probe header per include directory and the generated shader include."""
    saved = R.REPO_ROOT, R.GEN_DIR
    generated = R.GEN_DIR.relative_to(R.REPO_ROOT)
    with tempfile.TemporaryDirectory() as name:
        root = Path(name)
        for directory in directories:
            (root / directory).mkdir(parents=True)
            (root / directory / PROBE).write_text("// probe 0\n")
        (root / generated).mkdir(parents=True)
        (root / generated / "s2r_builtins.inc").write_text("// generated\n")
        R.REPO_ROOT, R.GEN_DIR = root, root / generated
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


def resolve_include(name, includer, search):
    """The repo file a quoted include names: next to the includer first, then along the -I directories."""
    for base in [includer.parent, *search]:
        candidate = (base / name).resolve()
        if candidate.is_file():
            return candidate
    return None


def included_files(directories):
    """Repo files the runtime sources include, directly or through each other, by a textual scan."""
    search = [R.REPO_ROOT / name for name in directories] + [R.GEN_DIR]
    pending = [path.resolve() for path in R.runtime_sources()]
    found = set()
    while pending:
        includer = pending.pop()
        text = includer.read_text(encoding="utf-8", errors="replace")
        for target in filter(None, (resolve_include(name, includer, search) for name in QUOTED_INCLUDE.findall(text))):
            if target not in found and R.REPO_ROOT.resolve() in target.parents:
                found.add(target)
                pending.append(target)
    return found


def unhashed_includes(directories):
    covered = {path.resolve() for path in R.digest_paths()}
    return sorted(str(path.relative_to(R.REPO_ROOT.resolve())) for path in included_files(directories) - covered)


def main():
    directories = include_directories()
    assert len(directories) >= 8, "the include directories were not read from the flags: %s" % directories
    missing = uncovered(directories)
    if missing:
        sys.exit("FAIL: header_digest() ignores a header change in %s (an edit there would reuse a stale cached "
                 "compile result)" % ", ".join(missing))
    unhashed = unhashed_includes(directories)
    if unhashed:
        sys.exit("FAIL: runtime sources include files the digest does not hash (an edit would reuse a stale cached "
                 "compile result): %s" % ", ".join(unhashed))
    print("OK: header_digest() covers all %d include directories of the sweep flags and every file the runtime "
          "sources include" % len(directories))


if __name__ == "__main__":
    main()
