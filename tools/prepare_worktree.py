"""Seed Switch object caches and initialize reference/ submodules in a worktree."""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

CACHE_NAMES = ("gen", "gen-patched", "patched", "native-generated")


def copy_tree_independent(src, dst):
    """Copy src to dst as independent files: reflink (copy-on-write) when the filesystem has it, else a plain copy.

    Never hardlinks: a build that rewrites an object in place would corrupt the main checkout's cache.
    """
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists():
        shutil.rmtree(dst)  # only reached for a directory tree with no files; cp would otherwise nest src inside it
    done = subprocess.run(["cp", "-a", "--reflink=auto", str(src), str(dst)], capture_output=True, text=True)
    if done.returncode != 0:
        raise RuntimeError(f"cache copy failed for {src}: {done.stderr.strip()}")


def has_files(directory):
    """Return True if directory exists and contains at least one file or symlink."""
    return directory.exists() and any(p.is_file() or p.is_symlink() for p in directory.rglob("*"))


def seed_caches(main_root, worktree):
    """Seed missing or file-less build/switch/<cache> directories from main_root into worktree."""
    results = []
    for name in CACHE_NAMES:
        src = main_root / "build" / "switch" / name
        dst = worktree / "build" / "switch" / name
        if has_files(dst):
            results.append(f"skipped (exists): {name}")
        elif not src.exists():
            results.append(f"skipped (missing in main): {name}")
        else:
            copy_tree_independent(src, dst)
            results.append(f"seeded: {name}")
    return results


def init_submodules(worktree):
    """Initialize reference/ submodules if missing."""
    proc = subprocess.run(
        ["git", "submodule", "update", "--init", "--recursive"],
        cwd=worktree,
        capture_output=True,
        text=True,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"git submodule update failed: {proc.stderr.strip()}")
    return "submodules: initialized"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--main-root", type=Path, required=True, help="Main checkout path")
    parser.add_argument("--worktree", type=Path, default=Path.cwd(), help="Target worktree path")
    parser.add_argument("--no-submodules", action="store_true", help="Skip git submodule update")
    args = parser.parse_args(argv)

    summary = seed_caches(args.main_root, args.worktree)
    if not args.no_submodules:
        summary.append(init_submodules(args.worktree))
    for line in summary:
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
