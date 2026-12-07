"""R1 static wiring check: [debug] thread_profile reaches the per-thread core and CPU log on Switch.

Host-only. The logic is tested by switch/tests/thread_profile_check.c (tools/check_switch_host_layer.py); this
script checks what only the link and the console can use: the ini key and its env var, the link-time
--wrap=pthread_create, the libnx glue (svcGetInfo with the new and the deprecated info id, the registration of
the main, game and input threads, the sampler in the heartbeat) and that the glue stays inert while the key is off.
Whether the console accepts the info ids and counts ticks like armGetSystemTick is UNVERIFIED (docs/sot/switch-cpu-cores.md).
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import package_switch_sdcard as packager  # noqa: E402

GLUE = "switch/runtime/switch_thread_profile_libnx.c"
GLUE_HEADER = "switch/runtime/switch_thread_profile_libnx.h"
PURE_SOURCES = ("thread_profile.c", "thread_profile_sample.c", "thread_profile_report.c", "thread_profile_format.c")
GLUE_SCENARIOS = ("off", "new", "old", "none", "total")


def text(relative):
    path = ROOT / relative
    if not path.is_file():
        sys.exit("FAIL: %s is missing" % relative)
    return path.read_text(encoding="utf-8")


def body(source, signature, label):
    """Text from the definition that starts with signature to its closing brace at column 0."""
    start = source.find(signature)
    if start < 0:
        sys.exit("FAIL: %s: no definition starting with %r" % (label, signature))
    return source[start:source.index("\n}\n", start)]


def require(relative, pattern, message):
    if not re.search(pattern, text(relative), re.S):
        sys.exit("FAIL: %s: %s" % (relative, message))


def check_ini_key():
    require("switch/launcher/ini_parse.h", r"bool thread_profile;", "launcher_config needs the thread_profile flag")
    require("switch/launcher/ini_parse.c", r"thread_profile = false", "the default ini must list thread_profile = false")
    require("switch/launcher/ini_values.c", r'"thread_profile"\)\)\s*return \(struct ini_assignment\)\{11, boolean\(value, &config->thread_profile\)\}',
            "[debug] thread_profile must be parsed as assignment id 11")
    require("switch/launcher/ini_values.c", r"PROFILE_ID_OFFSET = 13", "PROFILE_ID_OFFSET must move past the new id (12, calib_marks)")
    require("switch/launcher/apply_settings_libnx.c", r'set_integer\("S2_THREAD_PROFILE",\s*config->thread_profile\)',
            "launcher must export S2_THREAD_PROFILE")


def check_packager_can_switch_it_on():
    base = packager.default_ini_text()
    staged = packager.apply_ini_settings(base, ["debug.thread_profile=true"])
    if "thread_profile = true\n" not in staged:
        sys.exit("FAIL: package_switch_sdcard.py --ini-set debug.thread_profile=true did not change the key")
    if staged.replace("thread_profile = true", "thread_profile = false") != base:
        sys.exit("FAIL: --ini-set debug.thread_profile=true changed more than the key")


def check_link():
    makefile = text("switch/Makefile")
    anchor = makefile.index("-Wl,--wrap=fatalThrow")
    block = makefile[makefile.rindex("ifeq ($(M3_LINK),1)", 0, anchor):makefile.index("\nendif", anchor)]
    if "-Wl,--wrap=pthread_create" not in block:
        sys.exit("FAIL: switch/Makefile M3 link does not pass -Wl,--wrap=pthread_create")
    for name in PURE_SOURCES:
        if "host/" + name not in makefile:
            sys.exit("FAIL: switch/Makefile does not link host/%s into the M3 NRO" % name)


def check_glue_registers_threads():
    source = text(GLUE)
    for needle in ("__wrap_pthread_create(", "__real_pthread_create(", "threadGetCurHandle(", "envGetMainThreadHandle(",
                   "thread_profile_reserve(", "thread_profile_attach(", "thread_profile_release(", "thread_profile_sample(",
                   '"S2_THREAD_PROFILE"', "armGetSystemTick(", "armGetSystemTickFreq(", "extern char _start[]"):
        if needle not in source:
            sys.exit("FAIL: %s lacks %r" % (GLUE, needle))
    wrapper = body(source, "int __wrap_pthread_create(", "pthread wrapper")
    if "malloc(" in wrapper or "calloc(" in wrapper:
        sys.exit("FAIL: __wrap_pthread_create must not allocate (the slot carries the start routine)")
    guard, registered = wrapper.find("return __real_pthread_create("), wrapper.find("create_registered(")
    if "enabled" not in wrapper or guard < 0 or registered < 0 or guard > registered:
        sys.exit("FAIL: __wrap_pthread_create must return __real_pthread_create, while the profile is off, before it reserves a slot")


def check_tick_sources():
    source = text(GLUE)
    new_id = re.search(r"InfoType_ThreadTickCount\b(?!Deprecated)", source)
    old_id = source.find("InfoType_ThreadTickCountDeprecated")
    if new_id is None or old_id < 0 or new_id.start() > old_id:
        sys.exit("FAIL: %s must try InfoType_ThreadTickCount before InfoType_ThreadTickCountDeprecated" % GLUE)
    for needle in ("TickCountInfo_Core0", "TickCountInfo_Total", "svcGetInfo(", "hosversionGet("):
        if needle not in source:
            sys.exit("FAIL: %s lacks %r" % (GLUE, needle))
    if "InfoType_IdleTickCount" in source:
        sys.exit("FAIL: idle ticks only work for the calling thread's core: the glue must ignore them")


def check_glue_on_host():
    """Build the glue with a libnx stand-in and real pthreads, wrapped like the M3 link, and run every scenario."""
    sources = ["switch/tests/thread_profile_glue_check.c", GLUE] + ["switch/host/" + name for name in PURE_SOURCES]
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "thread_profile_glue_check"
        build = subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-pthread", "-D_start=test_image_start",
                                "-Wl,--wrap=pthread_create", "-Iswitch/tests", "-Iswitch/tests/libnx_stub", "-Iswitch/host",
                                "-Iswitch/runtime", *sources, "-o", str(binary)], cwd=ROOT, capture_output=True, text=True)
        if build.returncode != 0:
            sys.exit("FAIL: the thread profile glue does not build against the libnx stand-in:\n" + build.stderr[-1500:])
        for scenario in GLUE_SCENARIOS:
            run = subprocess.run([str(binary), scenario], capture_output=True, text=True, timeout=60)
            if run.returncode != 0 or "thread_profile_glue checks passed" not in run.stdout:
                sys.exit("FAIL: glue scenario %r (exit %d):\n%s%s" % (scenario, run.returncode, run.stdout[-1500:], run.stderr[-500:]))


def check_main_uses_it():
    main = text("switch/m3/src/main.c")
    for needle in ('#include "../../runtime/switch_thread_profile_libnx.h"', "switch_thread_profile_start(",
                   'switch_thread_profile_register_self("game")', 'switch_thread_profile_name_next("input")'):
        if needle not in main:
            sys.exit("FAIL: switch/m3/src/main.c lacks %r" % needle)
    beat = body(main, "static void heartbeat_with_backing(", "heartbeat")
    if "switch_thread_profile_tick(" not in beat:
        sys.exit("FAIL: heartbeat_with_backing does not run the thread profile sampler")


def check_sweep_and_header():
    text(GLUE_HEADER)
    require("switch/m3_compile_sweep.json", r'"%s": "pass"' % re.escape(GLUE), "the compile sweep snapshot has no 'pass' entry for the glue")


def check_docs():
    require("docs/sot/switch.md", r"\[debug\] thread_profile", "docs/sot/switch.md must describe [debug] thread_profile")
    require("docs/sot/switch-cpu-cores.md", r"\*\*R1, measure\.\*\*.*?IMPLEMENTED.*?UNVERIFIED",
            "R1 must read IMPLEMENTED with the console behaviour UNVERIFIED")


def main():
    check_ini_key()
    check_packager_can_switch_it_on()
    check_link()
    check_glue_registers_threads()
    check_glue_on_host()
    check_tick_sources()
    check_main_uses_it()
    check_sweep_and_header()
    check_docs()
    print("OK: thread_profile wiring")


if __name__ == "__main__":
    main()
