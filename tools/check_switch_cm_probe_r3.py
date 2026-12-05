#!/usr/bin/env python3
"""Host check for Rodada 3 large-object / 64 MiB cm_probe in switch/m3/src/main.c."""
from __future__ import annotations

import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAIN_C = ROOT / "switch" / "m3" / "src" / "main.c"
COLLECT = ROOT / "tools" / "collect_hw_logs.py"

REQUIRED_MARKERS = (
    "SIMS2_CM_PROBE_LARGE",
    "SIMS2_CM_PROBE_64M_MULTI",
    "SIMS2_CM_PROBE_R3_DONE",
    "0x4000000",
)


def check_main_c() -> None:
    text = MAIN_C.read_text(encoding="utf-8")
    missing = [m for m in REQUIRED_MARKERS if m not in text]
    assert not missing, f"switch/m3/src/main.c missing R3 markers: {missing}"
    assert "CodeMapOperation_UnmapOwner" in text and "svcCloseHandle" in text


def check_collect_logs() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        sd = Path(tmp) / "sd"
        sims2 = sd / "switch" / "sims2"
        sims2.mkdir(parents=True)
        (sims2 / "sims2-log.txt").write_text(
            "SIMS2_CM_PROBE_LARGE size=0x4000000 stage=ok result=0x0\n"
            "SIMS2_CM_PROBE_64M_MULTI count=10 stage=ok result=0x0\n"
            "SIMS2_CM_PROBE_R3_DONE\n",
            encoding="utf-8",
        )
        proc = subprocess.run(
            [sys.executable, str(COLLECT), "--sd", str(sd), "--out", str(Path(tmp) / "out")],
            capture_output=True, text=True, check=True,
        )
        for m in REQUIRED_MARKERS[:-1]:
            assert m in proc.stdout, f"collect_hw_logs.py omitted {m}"


def main() -> int:
    check_main_c()
    check_collect_logs()
    print("switch cm_probe r3 checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
