#!/usr/bin/env python3
"""Task 12b check: the host path handling accepts "sdmc:/switch/sims2/..." paths unchanged.

Builds a temporary cwd holding a directory literally named "sdmc:" with the M3 layout, compiles
android/tools/sdmc_paths_check.c with the real files, registry, settings, dircache and log code
(core.c's log section is sliced out as tools/check_path_resolution.py slices files.c), runs it
there, and asserts the ADR 0004 "Host paths" table exists."""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HOST = ROOT / "android/host"
TEST = ROOT / "android/tools/sdmc_paths_check.c"
ADR = ROOT / "docs/adr/0004-switch-m3-host-runtime-facts.md"
HOST_SOURCES = ("files", "registry", "zip_files", "dircache", "iostat", "readcache", "sims2_settings",
                "settings_policy", "settings_commit", "settings_xml", "graphics_preset")
FLAGS = ["-std=gnu11", "-w", "-D_GNU_SOURCE", "-DVOID_DESKTOP_TEST", "-DVOID_HAS_CASTAWAY", "-O1", "-pthread",
         "-Itools/desktop/include", "-Iandroid/runtime", "-Iandroid/host", "-Iandroid/launcher/native"]
LAYOUT_DIRECTORIES = ("game/EP9/TSBin", "userdata", "images")
PLACEHOLDERS = {"game/EP9/TSBin/Sims2EP9.exe": b"MZ!\n", "game/EP9/TSBin/ijl15.dll": b"MZ!\n"}
ADR_ROWS = ("void_files_init", "sims2.log", "registry.txt", "userProps.xml", "overlay", "shaders", "binaries")
STUBS = r'''
#include "host.h"
#include "sims2_extender.h"
#include "sims2_settings.h"
#include "zip_files.h"
#include "zipmount.h"
uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_from[ICALL_TRACE_SIZE], g_icall_trace_idx; /* settings_commit.c names the caller */
recomp_machine_t g_m; /* referenced by inlined register macros, never used by the paths */
void void_set_last_error(uint32_t code) { (void)code; }
void void_blocking_begin(void) {}
void void_blocking_end(void) {}
uint64_t void_monotonic_ns(void) { return 0; }
uint32_t void_tick_ms(void) { return 0; }
int void_is_main_guest_thread(void) { return 0; } /* iostat.c asks it on every counted call; threads.c is not linked */
void s2_extender_custom_content(int enabled) { (void)enabled; }
int s2_loading_animations(void) { return 0; }
double s2_extender_ui_reference(void) { return 0; }
void void_input_set_screen_size(int width, int height) { (void)width; (void)height; }
void s2_ui_scale_requested(int scale) { (void)scale; }
void s2_preview_hooks_init(void) {}
zm_mount *zm_from_env(const char *name) { (void)name; return NULL; }
const zm_entry *zm_find(const zm_mount *mount, const char *path) { (void)mount; (void)path; return NULL; }
'''


def log_slice():
    text = (HOST / "core.c").read_text()
    start = text.index("static int log_in_signal;")   # the log section now includes log_queue.inc
    end = text.index("/* ------------------------------------------------------------- dispatch */")
    return '#include "host.h"\n#include <errno.h>\n#include <stdatomic.h>\n#include <unistd.h>\n' + text[start:end]


def build(folder):
    objects = []
    for name in HOST_SOURCES:
        target = folder / (name + ".o")
        # The Switch-only missing-game-root guard in files.c is enabled by this macro on the host.
        extra = ["-DVOID_FILES_REQUIRE_GAME_ROOT"] if name == "files" else []
        subprocess.run(["cc"] + FLAGS + extra + ["-c", str(HOST / (name + ".c")), "-o", str(target)], cwd=ROOT, check=True)
        objects.append(str(target))
    for name, text in (("log_slice", log_slice()), ("stubs", STUBS)):
        source = folder / (name + ".c")
        source.write_text(text)
        target = folder / (name + ".o")
        subprocess.run(["cc"] + FLAGS + ["-c", str(source), "-o", str(target)], cwd=ROOT, check=True)
        objects.append(str(target))
    binary = folder / "sdmc_paths_check"
    # Symbols the test never calls (renderer, guest memory) stay unresolved on purpose; a call would crash the test.
    subprocess.run(["cc"] + FLAGS + [str(TEST)] + objects + ["-Wl,--unresolved-symbols=ignore-all", "-lm", "-ldl", "-lz",
                   "-o", str(binary)], cwd=ROOT, check=True)
    return binary


def make_layout(work):
    for directory in LAYOUT_DIRECTORIES:
        (work / "sdmc:/switch/sims2" / directory).mkdir(parents=True)
    for relative, content in PLACEHOLDERS.items():
        (work / "sdmc:/switch/sims2" / relative).write_bytes(content)


def run_test():
    with tempfile.TemporaryDirectory() as build_folder, tempfile.TemporaryDirectory() as work_folder:
        binary = build(Path(build_folder))
        work = Path(work_folder)
        make_layout(work)
        subprocess.run([str(binary)], cwd=work, check=True)


def check_adr_table():
    text = ADR.read_text()
    if "## Host paths" not in text:
        sys.exit("ADR 0004 has no Host paths section")
    section = text.split("## Host paths", 1)[1].split("\n## ", 1)[0]
    missing = [row for row in ADR_ROWS if row not in section]
    if missing:
        sys.exit("ADR 0004 Host paths lacks rows for %s" % missing)
    if not re.search(r"sdmc:/switch/sims2/userdata", section):
        sys.exit("ADR 0004 Host paths does not name the userdata location")


def main():
    run_test()
    check_adr_table()
    print("switch m3 paths OK")


if __name__ == "__main__":
    main()
