"""Static wiring check: the Switch port keeps at most SWITCH_FD_CAP native file descriptors open.

Console run 20261208-124428: the native descriptor count (SIMS2_SWITCH_FS open=) rose from 21 to 502 through lazy opens
of about 500 distinct game .package files, which the game keeps open for the session. The next CREATE_NEW failed with
raw_result=0x00274002 (FS 5024) in the same tick, and every create failed after it. This check pins the release and
reopen path that bounds the count: an idle package descriptor is closed and reopened on its next use (the lazy path),
and it is never reopened with O_TRUNC, O_CREAT or O_EXCL.

Console run 20261208-172641 (build b0bfac1): every release failed with I/O error (480 of 480), so the count stayed at
502. The release called stat() on the path; libnx's stat opens the file again, and that open is refused while the
handle is open for writing. The release therefore never touches the path, and a failed release logs the step and the
raw Horizon Result.

Upstream 0.5.2-dev records every package the game creates under Downloads/ or Temp/ together with a duplicate of its
descriptor (package_note_created). libnx's fcntl() answers F_DUPFD_CLOEXEC with the value EOPNOTSUPP (95) instead of -1
(E1), so the record would keep 95 as a descriptor and close it at the next removal or move, whatever fd 95 is by then. A
dup() works (libsysbase's handle manager) but keeps the writer's file open, and Horizon refuses a second open of a file
held for writing. On Switch the record holds no descriptor. DUP_SITES lists every F_DUPFD use in the sources and why it
is safe, so a new one that a later upstream merge brings fails here and is looked at.

Run: python3 tools/check_switch_fd_cap.py   (exit 0 when every wiring point is present)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHECKS = (
    ("android/host/host.h", r'uint32_t void_object_refs\(void_object \*object\);', "host.h declares the object reference count"),
    ("android/host/threads.c", r'uint32_t void_object_refs\(void_object \*object\)\s*\{', "threads.c reads the count under the handle lock"),
    ("android/host/files.c", r'#define SWITCH_FD_CAP 128u', "the descriptor cap is a named constant of 128"),
    ("android/host/files.c", r'static int file_is_package\(const char \*path\)', "only game packages are released"),
    ("android/host/files.c", r'if \(!file_is_package\(f->host_path\)\) return 0;', "file_releasable admits only package handles"),
    ("android/host/files.c", r'int unsynced;', "a handle records the writes it has not yet synced"),
    ("android/host/files.c", r'static int file_flush\(file_t \*f\)\s*\{\s*if \(!f \|\| !f->wlen\) return 0;\s*#if VOID_PLATFORM_IS_SWITCH\s*f->unsynced = 1;', "a buffered flush marks the handle unsynced"),
    ("android/host/files.c", r'f->unsynced = 1;\s*#endif\s*ssize_t put;', "a direct write marks the handle unsynced"),
    ("android/host/files.c", r'f->unsynced = 1;\s*#endif\s*int error = write_back_released\(f->fd, f->path_key, pos\);', "SetEndOfFile marks the handle unsynced before it truncates"),
    ("android/host/files.c", r'if \(\(protect & 0xFFu\) == 0x04u \|\| \(protect & 0xFFu\) == 0x40u\) f->unsynced = 1;', "a writable mapping marks the handle unsynced"),
    ("android/host/files.c", r'if \(f->unsynced\) \{\s*int error = sync_file_data\(f->fd, NULL\);\s*if \(error\) return error;', "a release syncs a dirty descriptor before it closes it"),
    ("android/host/files.c", r'int release_failed;', "a handle whose release failed is recorded"),
    ("android/host/files.c", r'f->release_failed\) return 0;', "a handle whose release failed is not picked again"),
    ("android/host/files.c", r'victim->release_failed = 1;\s*void_log\([^;]*;\s*continue;', "the trim moves on to the next handle after a failed release"),
    ("android/host/files.c", r'static void files_trim_descriptors\(file_t \*keep\)', "the trim closes idle descriptors down to the cap"),
    ("android/host/files.c", r'static int file_release_descriptor\(file_t \*f, const char \*\*step\)', "a release reports the step that failed"),
    ("android/host/files.c", r'release failed at %s \(%s, raw_result=0x%08x\)', "a failed release logs the step and the raw Horizon Result"),
    ("android/host/files.c", r'lazy_flags &= ~\(O_TRUNC \| O_CREAT \| O_EXCL\)', "a released handle reopens without truncating or creating"),
    ("android/host/files.c", r'void_object_refs\(f->owner\) == 1', "only a handle with no operation in flight and no duplicate is released"),
    ("android/host/files.c", r'static int file_releasable\(file_t \*f, file_t \*keep\)\s*\{[^}]*f->direct_size >= 0 \|\| f->direct_read_fd >= 0\) return 0;',
     "a handle in direct mode (0.5.2-dev: reads through its own O_DIRECT descriptor, which a reopen does not restore) is never released"),
    ("android/host/files.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*files_trim_descriptors\(f\);', "the trim runs from the Switch-only lazy open"),
    ("android/host/files.c", r'handle cap live=%u peak=%u cap=%u released=%u reopened=%u', "the cap state is logged periodically"),
    ("android/host/files.c", r'if \(p->created_fd >= 0\) close\(p->created_fd\);\n#if VOID_PLATFORM_IS_SWITCH\n[^#]*p->created_fd = -1;\n\s*p->created = 1;\n'
     r'#else\n\s*p->created_fd = fcntl\(fd, F_DUPFD_CLOEXEC, 0\);\n\s*p->created = p->created_fd >= 0;\n#endif',
     "a package the game created is recorded without a duplicate descriptor on Switch (0.5.2-dev package_note_created: libnx's fcntl answers 95, E1)"),
)
# (file, function body, forbidden pattern, message): the body must exist and must not contain the pattern.
FORBIDDEN = (
    (
        "android/host/files.c",
        r'static int file_release_descriptor\(file_t \*f, const char \*\*step\)\s*\{.*?\n\}\n',
        r'\bstat\s*\(',
        "a release never opens the path again (a second open of a handle held for writing is refused)",
    ),
)


COMMENTS = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
DUP_CALL = re.compile(r"\bF_DUPFD(?:_CLOEXEC)?\b")
# path relative to the repo root -> (number of F_DUPFD uses allowed, why each is safe on Switch)
DUP_SITES = {
    "android/host/files.c": (2, "package_note_created (the #else branch: the Switch branch holds no duplicate) and "
                                "void_files_flush_for_pause (only android_main.c calls it, which the Switch build does not compile)"),
    "android/host/readcache.c": (1, "ensure_entry, in the #else of RC_REOPEN_PATH (the Switch build reopens the path instead, E1)"),
}


def dup_sources():
    """Every C source of the runtime and of switch/ (host tests excluded)."""
    runtime = sorted(ROOT.glob("android/host/*.c")) + sorted(ROOT.glob("android/render/*.c"))
    switch = sorted(path for path in (ROOT / "switch").rglob("*.c") if "tests" not in path.relative_to(ROOT).parts)
    return runtime + switch


def dup_failures(sites=None):
    """FAIL lines for F_DUPFD uses (comments ignored) beyond DUP_SITES: libnx answers them with the value 95, never -1."""
    allowed_by_path = DUP_SITES if sites is None else sites
    failures = []
    for path in dup_sources():
        relative = path.relative_to(ROOT).as_posix()
        found = len(DUP_CALL.findall(COMMENTS.sub("", path.read_text(encoding="utf-8", errors="replace"))))
        allowed, why = allowed_by_path.get(relative, (0, ""))
        if found != allowed:
            failures.append("%s: %d F_DUPFD use(s), %d allowed%s; libnx's fcntl answers it with the value 95 (E1): hold no duplicate "
                            "on Switch, then update DUP_SITES" % (relative, found, allowed, " (%s)" % why if why else ""))
    return failures


def main() -> int:
    for relative, pattern, message in CHECKS:
        if not re.search(pattern, (ROOT / relative).read_text(encoding="utf-8"), re.S):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    for relative, scope, pattern, message in FORBIDDEN:
        body = re.search(scope, (ROOT / relative).read_text(encoding="utf-8"), re.S)
        if not body or re.search(pattern, body.group(0)):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    failures = dup_failures()
    for failure in failures:
        print("FAIL: " + failure)
    if failures:
        return 1
    print("OK: Switch native descriptor cap wiring and no F_DUPFD use beyond DUP_SITES")
    return 0


if __name__ == "__main__":
    sys.exit(main())
