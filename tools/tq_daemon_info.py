"""Where the running daemon's code lives, and whether that code is stale."""
import os
from pathlib import Path

SOURCE_FILE = "daemon.source"
SCRIPT_NAME = "tq.py"


def source_file(context):
    return context.store.root / SOURCE_FILE


def record_source(context, script):
    """Called by the daemon itself: remember `pid` and the script it runs (pid guards stale files)."""
    source_file(context).write_text("%d\n%s\n" % (os.getpid(), script))


def forget_source(context):
    source_file(context).unlink(missing_ok=True)


def recorded_source(context, pid):
    try:
        recorded_pid, script = source_file(context).read_text().splitlines()[:2]
    except (FileNotFoundError, ValueError):
        return None
    return script if int(recorded_pid) == pid else None


def process_script(pid):
    """Script path from /proc/<pid>/cmdline (daemons that predate the source file); None if unreadable."""
    try:
        arguments = Path("/proc/%d/cmdline" % pid).read_bytes().decode(errors="replace").split("\0")
        working_directory = os.readlink("/proc/%d/cwd" % pid)
    except OSError:  # process gone or /proc hidden by a sandbox
        return None
    for argument in arguments:
        if argument.endswith(SCRIPT_NAME):
            return str(Path(working_directory) / argument)
    return None


def daemon_source(context, pid):
    """Path of the code the live daemon `pid` runs, or None when unknown."""
    if not pid:
        return None
    return recorded_source(context, pid) or process_script(pid)


def is_stale(source, main):
    """True when the running code no longer exists or is not the main checkout's tq.py."""
    if source is None:
        return False
    wanted = (Path(main) / "tools" / SCRIPT_NAME).resolve()
    return not Path(source).exists() or Path(source).resolve() != wanted


def modules_newer_than(main, pid_file):
    """True when any tools/tq*.py module is newer than pid_file."""
    if not pid_file or not Path(pid_file).is_file():
        return False
    pid_mtime = Path(pid_file).stat().st_mtime
    tools_dir = Path(main) / "tools"
    return any(p.stat().st_mtime > pid_mtime for p in tools_dir.glob("tq*.py"))


def daemon_state(context, pid):
    source = daemon_source(context, pid)
    store = getattr(context, "store", None)
    pid_file = (store.root / "daemon.pid") if store is not None else None
    stale = is_stale(source, context.main) or (pid is not None and modules_newer_than(context.main, pid_file))
    return {"daemon_source": source, "daemon_stale": stale}
