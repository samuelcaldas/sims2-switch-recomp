"""Git state of a worktree and the cache key derived from it."""
import hashlib
import json
import os
import subprocess
from pathlib import Path

from tq_errors import InvalidInput
from tq_paths import READ_ONLY_GIT_ENVIRONMENT, run_git

UNKEYED_ARGUMENTS = ("timeout",)
LARGE_FILE_BYTES = 32 * 1024 * 1024


def git_bytes(worktree, *arguments):
    completed = subprocess.run(["git", "-C", str(worktree), *arguments], capture_output=True,
                               env=dict(os.environ, **READ_ONLY_GIT_ENVIRONMENT))
    if completed.returncode != 0:
        raise InvalidInput("git %s failed in %s" % (arguments[0], worktree))
    return completed.stdout


def file_digest(path):
    """Content hash, or size only for very large files."""
    if path.stat().st_size > LARGE_FILE_BYTES:
        return "size:%d" % path.stat().st_size
    return hashlib.sha256(path.read_bytes()).hexdigest()


def untracked_digest(worktree, digest):
    names = git_bytes(worktree, "ls-files", "-o", "--exclude-standard", "-z").split(b"\0")
    for name in sorted(filter(None, names)):
        digest.update(name + b"\0")
        digest.update(file_digest(Path(worktree) / name.decode()).encode())
    return bool(names[:-1])


def git_block(worktree):
    """{head, tree, dirty, diff_sha256}: diff covers `git diff HEAD` plus untracked files."""
    diff = git_bytes(worktree, "diff", "HEAD")
    digest = hashlib.sha256(diff)
    untracked = untracked_digest(worktree, digest)
    return {"head": run_git(worktree, "rev-parse", "HEAD"),
            "tree": run_git(worktree, "rev-parse", "HEAD^{tree}"),
            "dirty": bool(diff) or untracked, "diff_sha256": digest.hexdigest()}


def cache_key(kind, arguments, git, inputs, versions):
    """sha256 over kind, normalised args, git tree and dirty hash, input hashes and tool versions."""
    keyed = {name: value for name, value in arguments.items() if name not in UNKEYED_ARGUMENTS}
    document = {"kind": kind, "args": keyed, "tree": git["tree"], "diff": git["diff_sha256"],
                "inputs": inputs, "versions": versions}
    return hashlib.sha256(json.dumps(document, sort_keys=True).encode()).hexdigest()


def load_versions(tools_directory):
    return json.loads((Path(tools_directory) / "tq_versions.json").read_text())
