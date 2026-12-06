#!/usr/bin/env python3
"""Host check for present honesty: s2r_present gates frame_presented on swap success and emits SIMS2_SWITCH_PRESENT_FAIL."""
from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
S2R_CORE = ROOT / "android" / "render" / "s2r_core.c"
S2R_GLES = ROOT / "android" / "render" / "s2r_gles.c"
MILESTONE_C = ROOT / "switch" / "runtime" / "switch_milestone.c"
RUNTIME_INC = ROOT / "switch" / "runtime"

HOST_TEST_C = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "switch_milestone.h"

static char captured[4096];
static size_t captured_len;

static void capture(const char *line)
{
    size_t n = strlen(line);
    if (captured_len + n + 2 < sizeof captured) {
        memcpy(captured + captured_len, line, n);
        captured_len += n;
        captured[captured_len++] = '\n';
        captured[captured_len] = '\0';
    }
}

int main(void)
{
    struct milestone_sink sink = {capture};
    switch_milestone_reset_for_test();
    switch_milestone_bind(&sink);
    switch_milestone_present_fail(7);
    assert(strstr(captured, "SIMS2_SWITCH_PRESENT_FAIL frame=7") != NULL);
    assert(strstr(captured, "SIMS2_SWITCH_FIRST_PRESENT") == NULL);
    switch_milestone_first_present();
    assert(strstr(captured, "SIMS2_SWITCH_FIRST_PRESENT frame=1") != NULL);
    return 0;
}
"""


def check_sources() -> int:
    core_text = S2R_CORE.read_text(encoding="utf-8")
    start = core_text.index("void s2r_present(")
    end = core_text.index("\n}", start) + 2
    body = core_text[start:end]
    if "void_android_frame_present_failed" not in body:
        print("FAIL: s2r_present does not call void_android_frame_present_failed on swap failure")
        return 1
    if "if (present_ok)" not in body:
        print("FAIL: s2r_present does not gate void_android_frame_presented on present_ok")
        return 1

    gles_text = S2R_GLES.read_text(encoding="utf-8")
    g_start = gles_text.index("static int gl_present(")
    g_end = gles_text.index("\n}", g_start) + 2
    g_body = gles_text[g_start:g_end]
    if "return 0;" not in g_body or "return presented;" not in g_body:
        print("FAIL: gl_present does not return 0/presented status")
        return 1
    return 0


def check_milestone_host() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        harness = tmp_path / "test_present_fail.c"
        exe = tmp_path / "test_present_fail"
        harness.write_text(HOST_TEST_C, encoding="utf-8")
        comp = subprocess.run(
            ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-DVOID_DESKTOP_TEST",
             f"-I{RUNTIME_INC}", str(MILESTONE_C), str(harness), "-o", str(exe)],
            capture_output=True, text=True,
        )
        if comp.returncode != 0:
            print(comp.stderr)
            return comp.returncode
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        if run.returncode != 0:
            print(run.stderr)
            return run.returncode
    return 0


def main() -> int:
    rc = check_sources()
    if rc != 0:
        return rc
    rc = check_milestone_host()
    if rc != 0:
        return rc
    print("switch present honesty checks OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
