"""Static wiring check: Switch code that saves a file by renaming over the old one uses rename_replace.

Purpose:
    libnx's rename never replaces an existing target (the FS service answers PathAlreadyExists, errno EEXIST). The
    console (hw-run-20261208-184150) and every emulator SD card kept registry.txt at its first save, with each later
    save left in registry.txt.tmp, and sims2-log.prev.txt kept the first rotated log. switch/host/rename_replace.h
    replaces the target safely; this check keeps every rename the Switch build compiles on it:
    - no bare rename( call in a source the Switch runtime, the M3 NRO or the launcher compiles, apart from ALLOWED;
    - the android/host save paths call void_rename_replace, which host.h maps to rename everywhere but Switch, so the
      desktop and Android builds stay token-for-token the same (tools/check_switch_m3_identity.py);
    - the Switch file layer refuses MoveFileEx(REPLACE_EXISTING) over a file the game holds open (Windows answers
      ERROR_ACCESS_DENIED) and runs a self-test of the export path when userdata/rename_selftest exists;
    - the registry load restores a replace cut short;
    - no bare chmod( or fchmod( call in those sources: libnx answers both with ENOSYS (its devoptab stubs, FAT has no
      permission bits), so a caller that treats the failure as a write error does nothing on Switch. Upstream 0.5.2-dev's
      startup template restore did exactly that (226 failed attempts, 0 files restored, +1.7 s on every boot in the
      emulator run 20261214-201135-5ecb44); it calls ud_fchmod, which is a no-op there and fchmod everywhere else.
    The helper's behaviour is tested on the host by switch/tests/rename_replace_check.c (check_switch_host_layer.py).

Inputs: none (reads the sources under the repo root). Environment: none.
Output: one OK or FAIL line on stdout; exit status 0 or 1.
Example: python3 tools/check_switch_rename_replace.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

COMMENTS = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
# path relative to the repo root -> (bare rename calls allowed, why)
ALLOWED = {
    "switch/host/file_system_posix.c": (1, "move_file is a no-replace API: it answers FILE_EXISTS before renaming"),
    "android/host/settings_xml.c": (2, "publish_claim is Linux only; publish_new needs libnx's no-replace rename (a new file must not clobber)"),
}
CHMOD_ALLOWED = {
    "android/host/settings_xml.c": (1, "compiled out on Switch"),
}
# (call name for the message, pattern of a bare call, ALLOWED-style table of the files that may hold some)
BARE_CALLS = (
    ("rename", re.compile(r"(?<![\w.>])rename\s*\("), ALLOWED),
    ("chmod/fchmod", re.compile(r"(?<![\w.>])f?chmod\s*\("), CHMOD_ALLOWED),
)
CHECKS = (
    ("android/host/host.h", r"#if VOID_PLATFORM_IS_SWITCH\s*\nint void_switch_rename_replace\(const char \*from, const char \*to\);\s*\n"
     r"int void_switch_rename_recover\(const char \*path, const char \*temp\);\s*\n#define void_rename_replace void_switch_rename_replace\s*\n"
     r"#else\s*\n#define void_rename_replace rename\s*\n#endif", "host.h maps void_rename_replace to the Switch helper, and to rename elsewhere"),
    ("android/host/files.c", r"#if VOID_PLATFORM_IS_SWITCH\n#include \"switch_hooks.h\"\n#include \"open_failures.h\"\n#include \"rename_replace.h\"\n#endif",
     "files.c includes the helper on Switch only"),
    ("android/host/files.c", r"int void_switch_rename_replace\(const char \*from, const char \*to\)\s*\{[^}]*rename_replace_with\(",
     "the Switch wrapper runs the helper"),
    ("android/host/files.c", r"rename replaced an existing file", "the wrapper logs the first replacements"),
    ("android/host/files.c", r"rename %s -> %s failed: errno=%d \(%s\) raw_result=0x%08x", "the wrapper logs failures with the Horizon result"),
    ("android/host/files.c", r"int void_switch_rename_recover\(const char \*path, const char \*temp\)\s*\{[^}]*rename_replace_recover\(",
     "the Switch recovery runs the helper"),
    ("android/host/files.c", r"if \(ok\) ok = !void_rename_replace\(temp, marker\);", "the neighbourhood session marker replaces its file"),
    ("android/host/files.c", r"#if VOID_PLATFORM_IS_SWITCH\n[^#]*renamed = void_rename_replace\(a, b\);\n#else\n\s*if \(downloads_package\(b\)\) \{\s*\n\s*renamed = syscall\(__NR_renameat2,",
     "move_file replaces through the helper on Switch, where the renameat2, link and /proc publication of a Downloads package (0.5.2-dev) is compiled out"),
    ("android/host/files.c", r"\} else renamed = void_rename_replace\(a, b\);\n#endif\n\s*if \(renamed && errno == EEXIST && downloads_package\(b\)\) package_deny\(b\);\s*\n\s*else if \(renamed\) void_set_last_error\(void_errno_to_win32\(errno\)\);",
     "any other move replaces through the helper, which host.h maps to rename off Switch (one preprocessed line, as upstream's)"),
    ("android/host/sims2_userdata.c", r"#if VOID_PLATFORM_IS_SWITCH\n[^#]*int void_switch_rename_replace\(const char \*from, const char \*to\);\n#define ud_rename void_switch_rename_replace\n#else\n#define ud_rename rename\n#endif",
     "the startup template restore names the Switch helper, and rename elsewhere (0.5.2-dev; preprocessed Android text stays upstream's)"),
    ("android/host/sims2_userdata.c", r"ud_still_empty\(dest, before, verify_direct\) && !ud_rename\(temp, dest\);",
     "the startup template restore replaces its empty reservation file through ud_rename (libnx rename would answer EEXIST and leave zero bytes)"),
    ("android/host/sims2_userdata.c", r"#if VOID_PLATFORM_IS_SWITCH\n[^#]*#define ud_fchmod\(descriptor, mode\) 0\n#else\n#define ud_fchmod fchmod\n#endif",
     "the startup template restore skips fchmod on Switch (libnx answers ENOSYS), and calls fchmod elsewhere (0.5.2-dev; preprocessed Android text stays upstream's)"),
    ("android/host/sims2_userdata.c", r"if \(ok && \(ud_fchmod\(fd, 0664\) \|\| fsync\(fd\)\)\) ok = 0;",
     "the startup template restore writes its temporary file through ud_fchmod, so a missing fchmod is not a write error on Switch"),
    ("android/host/files.c", r"#if VOID_PLATFORM_IS_SWITCH\n\s*if \(exists && replace_target_open\(b\)\) goto done;\n#endif",
     "move_file refuses a replace over a file the game holds open, on Switch only"),
    ("android/host/files.c", r"static int replace_target_open\(const char \*host\)\s*\{.*?ERROR_ACCESS_DENIED_", "the refusal answers ERROR_ACCESS_DENIED"),
    ("android/host/files.c", r"\"%s/rename_selftest\"", "the MoveFileEx self-test is gated by userdata/rename_selftest"),
    ("android/host/files.c", r"static void rename_selftest\(void\)\s*\{.*?move_file_ex\(", "the self-test goes through move_file_ex, as MoveFileExA does"),
    ("android/host/files.c", r"#if VOID_PLATFORM_IS_SWITCH\n\s*create_boot_probes\(\);\n\s*rename_selftest\(\);\n#endif",
     "the self-test runs before the first guest create, on Switch only"),
    ("android/host/registry.c", r"if\(!ok\|\|void_rename_replace\(tmp,store_path\)\)\{unlink\(tmp\);", "registry saves replace registry.txt"),
    ("android/host/registry.c", r"#if VOID_PLATFORM_IS_SWITCH\n[^#]*void_switch_rename_recover\(store_path, ", "the registry load restores a replace cut short, on Switch only"),
    ("android/host/d3d9_shader.c", r"if \(!ok \|\| void_rename_replace\(partial, marker\)\) unlink\(partial\);", "the program cache marker replaces its file"),
    ("android/host/d3d9_shader.c", r"if \(ok && void_rename_replace\(temp, path\) == 0\)", "a program cache entry replaces its file"),
    ("android/host/zip_files.c", r"if \(!result && void_rename_replace\(temporary, host\)\)", "a zip entry copy replaces its file"),
    ("android/host/settings_xml.c", r"#if defined\(__SWITCH__\)\n#include \"host.h\"\n#define publish_replace void_rename_replace\n#else\n#define publish_replace rename\n#endif",
     "the shared property XML writer (upstream 0.6-dev: UI scale, saved options, port graphics choices) names the Switch helper, and rename elsewhere"),
    ("android/host/settings_xml.c", r"if\(ready\)ok=!publish_replace\(temporary,path\);", "an existing property XML document is replaced"),
    ("android/host/settings_xml.c", r"#if !defined\(__SWITCH__\)[^\n]*\n[^#]*fchmod\(fd,[^#]*#endif", "the property XML writer has no fchmod on Switch"),
    ("android/host/graphics_preset.c", r"durable=!void_rename_replace\(temporary,snapshot_path\);", "the graphics preset restore snapshot replaces its file"),
    ("android/host/files.c", r"ok = ok && !void_rename_replace\(part, host\);", "the camera defaults overlay replaces its file"),
    ("android/host/files.c", r"if \(ok && void_rename_replace\(temporary, destination\)\) ok = 0;", "the damaged package report replaces its file"),
    ("android/host/sims2_cs_overlay.c", r"if \(closed \|\| void_rename_replace\(temporary, target\)\) goto done;",
     "the reconstructed Castaway UI package replaces its file (upstream 0.5-dev)"),
    ("switch/launcher/file_log.c", r"#include \"\.\./host/rename_replace\.h\"", "file_log.c includes the helper by a path every build finds"),
    ("switch/launcher/file_log.c", r"\(void\)rename_replace\(target, paths->prev\);", "the launch rotation replaces the previous log"),
    ("switch/launcher/file_log.c", r"\(void\)rename_replace\(paths->older, paths->prev_older\);", "the launch rotation replaces the previous older segment"),
    ("switch/launcher/file_log.c", r"\(void\)rename_replace\(log->path, log->older_path\);", "a rolled segment replaces the older segment"),
    ("switch/host/file_system_posix.c", r"#include \"rename_replace\.h\"", "file_system_posix.c includes the helper"),
    ("switch/host/file_system_posix.c", r"if \(rename_replace\(temp, full\) == 0\)", "write_atomic replaces its file"),
    ("switch/render/probe_services.c", r"int void_switch_rename_replace\(const char \*from, const char \*to\)\s*\{[^}]*rename_replace\(",
     "the GLES probe (switch/render/renderer.mk) links d3d9_shader.c without files.c, so it defines the Switch rename itself"),
)


def switch_sources():
    """Every C source a Switch build compiles: the runtime list of build_switch_runtime.py plus all of switch/."""
    import build_switch_runtime
    runtime = [path for path in build_switch_runtime.runtime_sources() if "reference" not in path.parts]
    switch = [path for path in (ROOT / "switch").rglob("*.c") if "tests" not in path.relative_to(ROOT).parts]
    return sorted(set(runtime) | set(switch))


def bare_calls():
    """FAIL lines for bare rename( and chmod( or fchmod( calls, comments ignored, outside the allowed tables."""
    failures = []
    for path in switch_sources():
        relative = path.relative_to(ROOT).as_posix()
        code = COMMENTS.sub("", path.read_text(encoding="utf-8", errors="replace"))
        for name, pattern, table in BARE_CALLS:
            found = len(pattern.findall(code))
            allowed, why = table.get(relative, (0, ""))
            if found != allowed:
                failures.append("%s: %d bare %s( call(s), %d allowed%s" % (relative, found, name, allowed, " (%s)" % why if why else ""))
    return failures


def wiring():
    """FAIL lines for missing wiring."""
    return ["%s: %s" % (relative, message) for relative, pattern, message in CHECKS
            if not re.search(pattern, (ROOT / relative).read_text(encoding="utf-8"), re.S)]


def main() -> int:
    failures = bare_calls() + wiring()
    for failure in failures:
        print("FAIL: " + failure)
    if failures:
        return 1
    print("OK: Switch renames over an existing file go through rename_replace and no bare chmod/fchmod (%d sources scanned)" % len(switch_sources()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
