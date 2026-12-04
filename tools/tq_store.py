"""File-backed queue state: flock-protected, atomically written JSON documents."""
import contextlib
import fcntl
import json
import os
import re
import secrets
import tempfile
import time
from pathlib import Path

from tq_errors import UnknownJob

IDENTIFIER_PATTERN = re.compile(r"^[A-Za-z0-9-]+$")
DIRECTORIES = ("jobs", "results", "logs", "tmp", "cache")
SECONDS_PER_DAY = 86400


class Store:
    """Owns the directory tree under the queue root."""

    def __init__(self, root):
        self.root = Path(root)
        for name in DIRECTORIES:
            (self.root / name).mkdir(parents=True, exist_ok=True)

    @contextlib.contextmanager
    def lock(self):
        """Exclusive cross-process lock for read-modify-write sequences."""
        with open(self.root / "queue.lock", "a") as handle:
            fcntl.flock(handle, fcntl.LOCK_EX)
            try:
                yield
            finally:
                fcntl.flock(handle, fcntl.LOCK_UN)

    def new_job_id(self):
        return "%s-%s" % (time.strftime("%Y%m%d-%H%M%S"), secrets.token_hex(3))

    def write_json(self, path, document):
        """Write atomically: temp file in the same filesystem, fsync, rename."""
        handle, temporary = tempfile.mkstemp(dir=self.root / "tmp", suffix=".json")
        with os.fdopen(handle, "w") as stream:
            json.dump(document, stream, indent=1, sort_keys=True)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)

    def read_json(self, path):
        with open(path) as stream:
            return json.load(stream)

    def path_for(self, directory, identifier):
        if not IDENTIFIER_PATTERN.match(identifier):
            raise UnknownJob("unknown id: %r" % identifier)
        return self.root / directory / (identifier + ".json")

    def save_job(self, job):
        self.write_json(self.path_for("jobs", job["id"]), job)

    def load_job(self, identifier):
        return self.load_existing("jobs", identifier)

    def save_result(self, result):
        self.write_json(self.path_for("results", result["id"]), result)

    def load_result(self, identifier):
        return self.load_existing("results", identifier)

    def has_result(self, identifier):
        return self.path_for("results", identifier).is_file()

    def load_existing(self, directory, identifier):
        path = self.path_for(directory, identifier)
        if not path.is_file():
            raise UnknownJob("unknown id: %s" % identifier)
        return self.read_json(path)

    def list_jobs(self):
        """All jobs, newest first."""
        jobs = [self.read_json(path) for path in (self.root / "jobs").glob("*.json")]
        return sorted(jobs, key=lambda job: (job["submitted_epoch"], job["id"]), reverse=True)

    def cache_store(self, key, result_id):
        self.write_json(self.root / "cache" / (key + ".json"), {"result": result_id})

    def cache_lookup(self, key):
        path = self.root / "cache" / (key + ".json")
        if not path.is_file():
            return None
        identifier = self.read_json(path)["result"]
        return self.load_result(identifier) if self.has_result(identifier) else None

    def prune(self, days):
        """Delete files older than `days`; return how many were removed."""
        cutoff = time.time() - days * SECONDS_PER_DAY
        removed = 0
        for name in ("jobs", "results", "logs", "cache"):
            for path in (self.root / name).iterdir():
                removed += self.remove_if_older(path, cutoff)
        return removed

    def remove_if_older(self, path, cutoff):
        if path.stat().st_mtime >= cutoff:
            return 0
        path.unlink()
        return 1
