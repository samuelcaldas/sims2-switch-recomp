"""Specific error types of the test queue; each maps to a CLI exit code in tq_commands."""


class TqError(Exception):
    """Base class: the message is shown to the caller."""


class InvalidInput(TqError):
    """Rejected before queueing: unknown kind, bad argument, bad worktree, unknown alias."""


class UnknownJob(TqError):
    """No job or result with that id."""


class DaemonError(TqError):
    """The worker could not be started, or a second worker was started."""


class NotRunnable(TqError):
    """A queued job cannot run; `reason` becomes the not_run reason (never a pass)."""

    def __init__(self, reason, message=None):
        super().__init__(message or reason)
        self.reason = reason
