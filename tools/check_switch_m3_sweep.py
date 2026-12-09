#!/usr/bin/env python3
"""Check the Switch runtime source selection and flags, then the docker compile sweep against its snapshot.

The snapshot switch/m3_compile_sweep.json records pass/fail per runtime source (the first-error text
is informational, only pass/fail is compared). Without a usable docker the sweep prints SKIPPED. The snapshot must
name exactly the runtime sources (checked without docker): a new runtime source needs its entry, "pass" when it compiles.
"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_switch_runtime as R
from switch_toolchain import DEFAULT_CONTEXT

SNAPSHOT = R.REPO_ROOT / "switch/m3_compile_sweep.json"
MUST_INCLUDE = ("android/host/core.c", "android/render/s2r_gles.c", "reference/mojoshader/mojoshader.c",
                "android/launcher/native/zipmount.c")
MUST_EXCLUDE = ("android/host/android_main.c", "android/host/perf_hint.c", "android/host/guest_mem_posix.c",
                "android/render/s2r_vulkan.c", "android/render/s2r_vkdriver.c", "android/host/audio.c")
REQUIRED_FLAGS = (
    "-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__ -DVOID_GUEST_BASE_RUNTIME -O2 "
    "-std=gnu11 -Wall -Wno-unused-function -Wno-unused-variable -DRECOMP_TRACE -D_setjmp=setjmp "
    "-D_longjmp=longjmp -fno-strict-aliasing -fwrapv -fvisibility=hidden -ffp-contract=off -fno-math-errno "
    "-ffunction-sections -Iswitch/compat/include -Iandroid/runtime -Iandroid/host -Iswitch/platform "
    "-I/opt/devkitpro/libnx/include -isystem /opt/devkitpro/portlibs/switch/include").split()


def check_sources():
    relative = {R.relative(path) for path in R.runtime_sources()}
    missing = [name for name in MUST_INCLUDE if name not in relative]
    present = [name for name in MUST_EXCLUDE if name in relative]
    if missing or present:
        sys.exit("runtime_sources: missing %s, wrongly present %s" % (missing, present))


def check_flags():
    flags = R.host_flags()
    absent = [flag for flag in REQUIRED_FLAGS if flag not in flags]
    if absent:
        sys.exit("host_flags missing %s" % absent)
    if flags.index("-Iswitch/compat/include") > flags.index("-Iandroid/host"):
        sys.exit("-Iswitch/compat/include must precede -Iandroid/host")
    render = R.flags_for(R.REPO_ROOT / "android/render/s2r_gles.c")
    mojo = R.flags_for(R.REPO_ROOT / "reference/mojoshader/mojoshader.c")
    if "-Ibuild/switch/gen" not in render or "-w" not in mojo or "-Iswitch/compat/include" in mojo:
        sys.exit("render/mojoshader flag sets are wrong")


def check_entry_hook():
    lines = (R.REPO_ROOT / "android/host/main.c").read_text().splitlines()
    calls = [i for i, line in enumerate(lines) if "void_call_guest(entry" in line]
    # The hook sits in its own guard block (an unguarded call would change desktop output), so the
    # call is the line before the closing #endif that directly precedes void_call_guest.
    if len(calls) != 1 or [line.strip() for line in lines[calls[0] - 3:calls[0]]] != [
            "#if VOID_PLATFORM_IS_SWITCH", "switch_milestone_entry(entry);", "#endif"]:
        sys.exit("main.c: switch_milestone_entry(entry) must be guarded and immediately precede void_call_guest(entry")


def check_snapshot():
    context = os.environ.get("SIMS2_DOCKER_CONTEXT", DEFAULT_CONTEXT)
    usable = subprocess.run(["docker", "--context", context, "info"], capture_output=True)
    if usable.returncode != 0:
        print("SKIPPED docker context %s is not usable; the compile sweep did not run" % context)
        return
    if not SNAPSHOT.is_file():
        sys.exit("missing snapshot %s" % SNAPSHOT)
    with tempfile.TemporaryDirectory() as folder:
        report = Path(folder) / "sweep.json"
        subprocess.run([sys.executable, str(R.REPO_ROOT / "tools/build_switch_runtime.py"),
                        "--compile-only", "--report", str(report)], check=True)
        compare(json.loads(report.read_text()), json.loads(SNAPSHOT.read_text()))


def check_snapshot_clean():
    """After Task 10 every runtime source compiles: the snapshot may hold no failure."""
    if not SNAPSHOT.is_file():
        sys.exit("missing snapshot %s" % SNAPSHOT)
    failing = [name for name, text in json.loads(SNAPSHOT.read_text()).items() if verdict(text) != "pass"]
    if failing:
        sys.exit("snapshot still lists failing files: " + ", ".join(failing))
    print("snapshot is clean")


def check_snapshot_lists_sources(snapshot=SNAPSHOT):
    """The snapshot names exactly the runtime sources, so a new source cannot be forgotten (no docker needed)."""
    if not snapshot.is_file():
        sys.exit("missing snapshot %s" % snapshot)
    listed = set(json.loads(snapshot.read_text()))
    wanted = {R.relative(path) for path in R.runtime_sources()}
    if listed != wanted:
        sys.exit("%s must list exactly the runtime sources: missing %s, stale %s (add or drop the entries; a new "
                 "source that compiles is \"pass\")" % (snapshot.name, sorted(wanted - listed), sorted(listed - wanted)))
    print("snapshot lists the %d runtime sources" % len(wanted))


def verdict(text):
    return text.split(":")[0]


def compare(observed, snapshot):
    names = sorted(set(observed) | set(snapshot))
    differing = [name for name in names if verdict(observed.get(name, "absent")) != verdict(snapshot.get(name, "absent"))]
    if differing:
        sys.exit("sweep differs from snapshot: " + ", ".join(differing))
    print("sweep matches snapshot: %d files" % len(names))


def check_cache_reuse():
    """A cached report is reused only while the object it describes is still the one in obj/."""
    with tempfile.TemporaryDirectory() as folder:
        obj = Path(folder) / "a.o"
        obj.write_bytes(b"compiled from source A")
        report = R.with_object_digest({"ok": True}, obj)
        if not R.object_matches(report, obj):
            sys.exit("cache: a fresh object does not match its report")
        obj.write_bytes(b"compiled from source B")
        if R.object_matches(report, obj):
            sys.exit("cache: a replaced object still matches the old report (stale object would be linked)")
        obj.unlink()
        if R.object_matches(report, obj):
            sys.exit("cache: a missing object matches")


def check_stale_objects():
    """Objects of sources that left the sweep (a deleted stub) must not reach the link's wildcard."""
    with tempfile.TemporaryDirectory() as folder:
        obj = Path(folder)
        (obj / "switch__runtime__gone.c.o").write_bytes(b"old")
        (obj / "android__host__core.c.o").write_bytes(b"new")
        stale = R.stale_objects(obj, [R.REPO_ROOT / "android/host/core.c"])
        if [path.name for path in stale] != ["switch__runtime__gone.c.o"]:
            sys.exit("stale objects not found: %s" % stale)


def main():
    check_stale_objects()
    check_cache_reuse()
    check_sources()
    check_flags()
    check_entry_hook()
    print("runtime_sources, host_flags and entry hook OK")
    check_snapshot_clean()
    check_snapshot_lists_sources()
    check_snapshot()


if __name__ == "__main__":
    main()
