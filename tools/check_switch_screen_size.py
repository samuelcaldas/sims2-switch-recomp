#!/usr/bin/env python3
"""Check the Switch screen size: the active [handheld]/[docked] profile's render_width x render_height.

The game renders at the screen size the host reports (android/host/sims2_settings.c s2_game_resolution),
like Android, which uses the phone's physical size. The launcher exports the profile size as
S2_SCREEN_WIDTH/S2_SCREEN_HEIGHT; switch_screen_size_from_env parses them (default 1280x720, clamped to
320x240..1920x1080), and switch_platform.c sizes the default nwindow to match before EGL allocates its
buffers. Without a size the host keeps its Android phone default of 2780x1264 (hw-run-20261205-172437).
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLATFORM = ROOT / "switch" / "runtime" / "switch_platform.c"
APPLY = ROOT / "switch" / "launcher" / "apply_settings_libnx.c"
SOURCE = ROOT / "switch" / "runtime" / "switch_screen_size.c"
TEST = r'''
#include <assert.h>
#include "switch_screen_size.h"
static void expect(const char *w, const char *h, int ew, int eh)
{
    int width = -1, height = -1;
    switch_screen_size_parse(w, h, &width, &height);
    assert(width == ew && height == eh);
}
int main(void)
{
    expect(0, 0, 1280, 720);
    expect("1920", "1080", 1920, 1080);
    expect("1600", "900", 1600, 900);
    expect("abc", "720", 1280, 720);
    expect("1920", "", 1280, 720);
    expect("1920x", "1080", 1280, 720);
    expect("4000", "3000", 1920, 1080);
    expect("100", "100", 320, 240);
    expect("-5", "720", 1280, 720);
    return 0;
}
'''
STATIC = (
    (PLATFORM, r"switch_screen_size_from_env\s*\(", "switch_platform.c does not read the profile screen size"),
    (PLATFORM, r"nwindowSetDimensions\s*\(", "switch_platform.c does not size the nwindow to the screen"),
    (APPLY, r'"S2_SCREEN_WIDTH"\s*,\s*profile->render_width', "launcher does not export S2_SCREEN_WIDTH"),
    (APPLY, r'"S2_SCREEN_HEIGHT"\s*,\s*profile->render_height', "launcher does not export S2_SCREEN_HEIGHT"),
    (APPLY, r'"PORT_OPTION_UI_FSR"\s*,\s*profile->ui_fsr', "launcher does not export PORT_OPTION_UI_FSR"),
    (APPLY, r'"PORT_OPTION_ADAPTIVE_UI"\s*,\s*profile->adaptive_ui', "launcher does not export PORT_OPTION_ADAPTIVE_UI"),
    (APPLY, r'"PORT_OPTION_MINIMAL_GRAPHICS"\s*,\s*gfx_values_any\(&profile->gfx\) \? 0 : profile->minimal_graphics\)',
     "launcher does not export PORT_OPTION_MINIMAL_GRAPHICS"),
)


def unit_test() -> list:
    if not SOURCE.is_file():
        return ["missing switch/runtime/switch_screen_size.c"]
    with tempfile.TemporaryDirectory() as directory:
        test = Path(directory) / "screen_size_test.c"
        binary = Path(directory) / "screen_size_test"
        test.write_text(TEST, encoding="utf-8")
        build = subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(SOURCE.parent),
                                str(test), str(SOURCE), "-o", str(binary)], capture_output=True, text=True)
        if build.returncode:
            return ["switch_screen_size.c does not build: " + build.stderr.strip()[:400]]
        if subprocess.run([str(binary)]).returncode:
            return ["switch_screen_size_parse returned a wrong size"]
    return []


def main() -> int:
    failures = unit_test()
    for path, pattern, message in STATIC:
        if not re.search(pattern, path.read_text(encoding="utf-8")):
            failures.append(message)
    for failure in failures:
        print(f"FAIL: {failure}")
    if failures:
        return 1
    print("switch screen size OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
