"""Static wiring check: CREATE_NEW failures on the Switch SD are explained in the log and retried without O_EXCL.

Console run 20261207-181918: 209,596 CreateFile(CREATE_NEW) calls for TempDBSegmentPackedFile_<n>.tmp all failed (no
CREATE_NEW ever succeeded) and the game retried with a new name for 27 minutes. The per-path failure log never fired
because every name was new. files.c now logs the errno of the first CREATE_NEW failures whatever the name, and on
Switch retries a failed O_EXCL create of a name known to be absent without O_EXCL (libnx's O_EXCL path fails when the
create call fails, the plain path goes on to open).

Console run 20261208-184150 confirmed the E13 fix (build 4aef781). The owner then asked to remove the create probe that
ran every iostat tick (it created and deleted userdata/Temp/void_probe_tick.txt every 2 s). The tick hook stays, for the
handle cap line; FORBIDDEN keeps the probe from coming back.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHECKS = (
    ("android/host/files.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*create_new_failure_note\(', "files.c must log CREATE_NEW failures by errno inside a Switch-only block"),
    ("android/host/files.c", r'CREATE_NEW failed errno=%d', "the log line must carry the errno"),
    ("android/host/files.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*~O_EXCL', "the O_EXCL retry must be Switch-only"),
    ("android/host/files.c", r'CREATE_NEW retried without O_EXCL', "the retry must be logged"),
    ("switch/runtime/switch_hooks.h", r'uint32_t switch_fs_last_result\(void\);', "hooks.h declares the raw Horizon Result accessor"),
    ("switch/runtime/switch_hooks.h", r'uint32_t switch_fs_probe_create\(const char \*host_path\);', "hooks.h declares the create probe"),
    ("switch/host/fs_probe_libnx.c", r'fsdevGetLastResult\(\)', "the raw Result comes from libnx fsdevGetLastResult"),
    ("switch/host/fs_probe_libnx.c", r'fsFsCreateFile\(.*fsFsDeleteFile\(', "the create probe deletes what it created"),
    ("switch/Makefile", r'host/fs_probe_libnx\.c', "the M3 NRO compiles the probe"),
    ("android/host/files.c", r'raw_result=0x%08x', "the CREATE_NEW failure log carries the raw Horizon Result"),
    ("android/host/files.c", r'switch_fs_probe_create\(', "the control creates run from the Switch-only failure path"),
    ("android/host/files.c", r'create_new_controls_done', "the control creates run once per boot"),
    ("switch/runtime/switch_hooks.h", r'uint32_t switch_fs_probe_create_existing\(const char \*host_path\);', "hooks.h declares the no-delete create probe"),
    ("switch/host/fs_probe_libnx.c", r'switch_fs_probe_create_existing\(const char \*host_path\)\s*\{(?:(?!fsFsDeleteFile)[^}])*\}', "the existing-name probe never deletes"),
    ("android/host/files.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*create_boot_probes\(\);', "the boot probes run Switch-only, before the first guest create"),
    ("android/host/files.c", r'create_probe_note\("boot missing parent"', "the boot probes log a missing-parent create"),
    ("android/host/files.c", r'create_probe_note\("boot existing name', "the boot probes log a create on an existing name"),
    ("android/host/files.c", r'void void_files_switch_tick\(void\)', "the iostat tick hook is exported (handle cap line)"),
    ("android/host/files.c", r'void void_files_switch_reopen_note\(const char \*path\)', "the reopen note is exported for readcache"),
    ("android/host/iostat.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*void_files_switch_tick\(\);', "iostat calls the tick hook on Switch only"),
    ("android/host/readcache.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*void_files_switch_reopen_note\(', "readcache logs the raw Result of a failed reopen on Switch only"),
)
FORBIDDEN = (
    ("android/host/files.c", r'void_probe_tick', "the 2 s create probe file is gone (owner, after the E13 fix)"),
    ("android/host/files.c", r'CREATE tick probe', "the 2 s create probe log is gone (owner, after the E13 fix)"),
    ("android/host/iostat.c", r'void_files_switch_tick_probe', "iostat no longer calls the create probe"),
)


def main() -> int:
    for relative, pattern, message in CHECKS:
        if not re.search(pattern, (ROOT / relative).read_text(encoding="utf-8"), re.S):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    for relative, pattern, message in FORBIDDEN:
        if re.search(pattern, (ROOT / relative).read_text(encoding="utf-8")):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    print("OK: CREATE_NEW diagnostics and retry wiring")
    return 0


if __name__ == "__main__":
    sys.exit(main())
