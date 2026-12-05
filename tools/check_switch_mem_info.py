#!/usr/bin/env python3
"""Host unit + static check for SIMS2_SWITCH_MEM formatter (TDD)."""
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
    switch_mem_info_format(buf, sizeof buf, 1000ULL, 250ULL, 2000ULL, 500ULL);
    assert(strcmp(buf, "SIMS2_SWITCH_MEM total=1000 used=250 limit=2000 cur=500") == 0);
    return 0;
}
"""


def main() -> int:
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        h_c = tmp_path / "harness.c"
        h_c.write_text(HARNESS_C, encoding="utf-8")
        bin_path = tmp_path / "mem_info_test"
        subprocess.run(
            ["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
             "-Iswitch/runtime", str(h_c), str(SRC), "-o", str(bin_path)],
            cwd=ROOT, check=True,
        )
        subprocess.run([str(bin_path)], check=True)
    main_c = (ROOT / "switch" / "m3" / "src" / "main.c").read_text(encoding="utf-8")
    if "switch_mem_info_format" not in main_c:
        print("FAIL: switch/m3/src/main.c does not call switch_mem_info_format")
        return 1
    print("PASS: check_switch_mem_info")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
