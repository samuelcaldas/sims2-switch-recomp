"""Locating the main checkout and validating worktrees (realpath based, symlink safe)."""
import subprocess
from pathlib import Path

from tq_errors import InvalidInput

WORKTREES_DIRECTORY = ".worktrees"


def run_git(directory, *arguments):
    """Return stripped stdout of `git -C directory ...`; raise InvalidInput when git fails."""
    completed = subprocess.run(["git", "-C", str(directory), *arguments], capture_output=True, text=True)
    if completed.returncode != 0:
        raise InvalidInput("not a git checkout: %s (%s)" % (directory, completed.stderr.strip()))
    return completed.stdout.strip()


def main_checkout(start):
    """The main checkout that owns `start` (which may be one of its worktrees)."""
    common = run_git(start, "rev-parse", "--path-format=absolute", "--git-common-dir")
    return Path(common).resolve().parent


def current_worktree(start):
    """Top-level directory of the worktree containing `start`."""
    return Path(run_git(start, "rev-parse", "--show-toplevel")).resolve()


def resolve_worktree(main, text):
    """Return the real path of `text`, which must be `main` or a directory under `main/.worktrees`."""
    real = Path(text).resolve()
    allowed_root = (main / WORKTREES_DIRECTORY).resolve()
    if not real.is_dir():
        raise InvalidInput("worktree is not a directory: %s" % text)
    if real == main.resolve() or allowed_root in real.parents:
        return real
    raise InvalidInput("worktree must be the main checkout or under its .worktrees/: %s" % text)
