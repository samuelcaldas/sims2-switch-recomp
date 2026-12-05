#!/usr/bin/env python3
"""Host unit + static check for optional 440Hz tone generator in M3 (TDD)."""
from __future__ import annotations

import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TONE_C = ROOT / "switch" / "audio" / "tone_440.c"
HARNESS_C = r"""
#include <assert.h>
#include <stdint.h>
#include "tone_440.h"

int main(void) {
    int16_t buf[960 * 2] = {0};
    struct tone_440 state = {0, 0};
    tone_440_fill(&state, buf, 960);
    for (int i = 0; i < 960 * 2; i++) assert(buf[i] == 0);
    state.enabled = 1;
    tone_440_fill(&state, buf, 960);
    int nz = 0;
    for (int i = 0; i < 960 * 2; i++) if (buf[i] != 0) nz++;
    assert(nz == 960 * 2);
    return 0;
}
"""


def main() -> int:
    if not TONE_C.is_file():
        print("FAIL: missing switch/audio/tone_440.c")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        h_c = tmp_path / "harness.c"
        h_c.write_text(HARNESS_C, encoding="utf-8")
        bin_path = tmp_path / "tone_test"
        subprocess.run(
            ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
             "-Iswitch/audio", str(h_c), str(TONE_C), "-o", str(bin_path)],
            cwd=ROOT, check=True,
        )
        subprocess.run([str(bin_path)], check=True)
    ini_h = (ROOT / "switch" / "launcher" / "ini_parse.h").read_text(encoding="utf-8")
    if not re.search(r"\bbool\b[^;]*\btone\b\s*[,;]", ini_h):
        print("FAIL: switch/launcher/ini_parse.h missing the tone field")
        return 1
    main_c = (ROOT / "switch" / "m3" / "src" / "main.c").read_text(encoding="utf-8")
    if "tone_440_fill" not in main_c:
        print("FAIL: switch/m3/src/main.c does not call tone_440_fill")
        return 1
    print("PASS: check_m3_tone")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
