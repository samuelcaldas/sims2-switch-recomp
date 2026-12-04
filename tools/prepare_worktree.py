"""Seed Switch object caches and initialize reference/ submodules in a worktree."""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

CACHE_NAMES = ("gen", "gen-patched", "patched", "native-generated")


def copy_or_hardlink_tree(src, dst):
    """Copy src directory to dst, using hardlinks when on the same filesystem."""
    dst.mkdir(parents=True, exist_ok=True)
    for root, dirs, files in os.walk(src):
        rel = Path(root).relative_to(src)
        target_dir = dst / rel
        target_dir.mkdir(parents=True, exist_ok=True)
        for name in files:
            s_file = Path(root) / name
            d_file = target_dir / name
            try:
                os.link(s_file, d_file)
            except OSError:
                shutil.copy2(s_file, d_file)


def seed_caches(main_root, worktree):
    """Seed missing build/switch/<cache> directories from main_root into worktree."""
    results = []
    for name in CACHE_NAMES:
        src = main_root / "build" / "switch" / name
        dst = worktree / "build" / "switch" / name
        if dst.exists() and any(dst.iterdir()):
            results.append(f"skipped (exists): {name}")
        elif not src.exists():
            results.append(f"skipped (missing in main): {name}")
        else:
            copy_or_hardlink_tree(src, dst)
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
