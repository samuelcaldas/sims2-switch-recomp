#!/usr/bin/env python3
"""Host unit + static check for SIMS2_SWITCH_BUILD and SIMS2_SWITCH_ENV (TDD)."""
from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "switch" / "runtime" / "switch_build_id.c"
HARNESS_C = r"""
#include <assert.h>
#include <string.h>
#include "switch_build_id.h"

int main(void) {
    char buf[160];
    switch_build_id_format(buf, sizeof buf, "abc1234", 1, "2026-12-05T01:30:00Z", "m3");
    assert(strcmp(buf, "SIMS2_SWITCH_BUILD sha=abc1234 dirty=1 built=2026-12-05T01:30:00Z kind=m3") == 0);
    assert(strcmp(switch_env_name(0), "unknown") == 0);
    assert(strcmp(switch_env_name(1), "emulator-or-blanked") == 0);
    assert(strcmp(switch_env_name(2), "console") == 0);
    assert(switch_env_detect(NULL) == SWITCH_ENV_UNKNOWN);
    assert(switch_env_detect("") == SWITCH_ENV_UNKNOWN);
    assert(switch_env_detect("RYU00000000000") == SWITCH_ENV_EMULATOR);
    assert(switch_env_detect("XAW00000000000") == SWITCH_ENV_EMULATOR);
    assert(switch_env_detect("XAJ00000000000") == SWITCH_ENV_EMULATOR);
    assert(switch_env_detect("XAW10012345678") == SWITCH_ENV_CONSOLE);
    return 0;
}
"""


def main() -> int:
    if not SRC.is_file():
        print("FAIL: missing switch/runtime/switch_build_id.c")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        h_c = tmp_path / "harness.c"
        h_c.write_text(HARNESS_C, encoding="utf-8")
        bin_path = tmp_path / "build_id_test"
        subprocess.run(
            ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
             "-Iswitch/runtime", str(h_c), str(SRC), "-o", str(bin_path)],
            cwd=ROOT, check=True,
        )
        subprocess.run([str(bin_path)], check=True)
    main_c = (ROOT / "switch" / "m3" / "src" / "main.c").read_text(encoding="utf-8")
    if "switch_build_id_format" not in main_c:
        print("FAIL: switch/m3/src/main.c does not call switch_build_id_format")
        return 1
    bsr = (ROOT / "tools" / "build_switch_runtime.py").read_text(encoding="utf-8")
    if "datetime.now" in bsr or "SOURCE_DATE_EPOCH" not in bsr:
        print("FAIL: build_switch_runtime.py still uses datetime.now or lacks SOURCE_DATE_EPOCH")
        return 1
    print("PASS: check_switch_build_id")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
