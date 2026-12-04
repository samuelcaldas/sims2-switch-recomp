"""Locating the main checkout and validating worktrees (realpath based, symlink safe)."""
import os
import subprocess
from pathlib import Path

from tq_errors import InvalidInput

WORKTREES_DIRECTORY = ".worktrees"
READ_ONLY_GIT_ENVIRONMENT = {"GIT_OPTIONAL_LOCKS": "0"}  # never refresh the index: .git may be read-only


def run_git(directory, *arguments):
    """Return stripped stdout of `git -C directory ...`; raise InvalidInput when git fails."""
    completed = subprocess.run(["git", "-C", str(directory), *arguments], capture_output=True, text=True,
                               env=dict(os.environ, **READ_ONLY_GIT_ENVIRONMENT))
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
