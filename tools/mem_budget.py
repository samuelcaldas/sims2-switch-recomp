#!/usr/bin/env python3
"""Reproducible memory budget breakdown for the Switch M3 NRO (parsed from C headers).

Inputs: --backing-config (default switch/platform/backing_config.h), --m3-boot-h (default switch/m3/src/m3_boot.h).
Environment: none. Output: JSON on stdout (the numbers behind docs/sot/switch-mem-budget.md).
Example: python3 tools/mem_budget.py
"""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MIB = 1024 * 1024
# Console run 20261209-123838 (E16), last "[mem]" line (android/host/iostat.c): host malloc includes the pool of
# that build (8 x 128 MiB); the total is SIMS2_SWITCH_MEM total= of the same run.
HOST_MALLOC_LOG_MB = 1710.0
POOL_IN_THAT_RUN_MIB = 1024.0
CONSOLE_TOTAL_BYTES = 3343908864
SHIFT_RE = re.compile(r"\((\d+)[uUlL]*\s*<<\s*(\d+)\)")
INT_RE = re.compile(r"#define\s+\w+\s+(\d+)[uUlL]*\b")


def parse_define_int(path: Path, macro: str) -> int:
    for line in path.read_text(encoding="utf-8").splitlines():
        if macro in line and line.lstrip().startswith("#define"):
            m = INT_RE.search(line)
            if m:
                return int(m.group(1))
    raise ValueError(f"integer macro {macro} not found in {path}")


def parse_define_mib(path: Path, macro: str) -> float:
    for line in path.read_text(encoding="utf-8").splitlines():
        if macro in line and line.lstrip().startswith("#define"):
            m = SHIFT_RE.search(line)
            if m:
                val = int(m.group(1)) << int(m.group(2))
                return round(val / MIB, 2)
    raise ValueError(f"macro {macro} not found in {path}")


def _budget_components(pool_mib: float, stack_mib: float, fb_mib: float) -> dict[str, float]:
    return {
        "backing_pool": pool_mib,
        "host_malloc_log_mb": HOST_MALLOC_LOG_MB,
        "game_thread_stack": stack_mib,
        "framebuffer_1280x720_rgba_double": fb_mib,
    }


def _headroom(pool_mib: float, reserve_mib: float) -> dict[str, float]:
    """What the console keeps for the host once the largest pool is bound (estimate: malloc only, no code or kernel)."""
    total_mib = round(CONSOLE_TOTAL_BYTES / MIB, 2)
    beyond_pool = round(HOST_MALLOC_LOG_MB - POOL_IN_THAT_RUN_MIB, 2)
    return {
        "console_total_mib": total_mib,
        "host_malloc_beyond_pool_mib": beyond_pool,
        "left_for_host_at_max_pool_mib": round(total_mib - pool_mib, 2),
        "slack_at_max_pool_mib": round(total_mib - pool_mib - beyond_pool, 2),
        "reserve_kept_by_pool_plan_mib": reserve_mib,
    }


def compute_budget(backing_h: Path, m3_boot_h: Path) -> dict[str, object]:
    pool_mib = parse_define_mib(backing_h, "SWITCH_BACKING_POOL_BYTES")
    chunk_mib = parse_define_mib(backing_h, "SWITCH_CHUNK_BYTES")
    max_objects = parse_define_int(backing_h, "SWITCH_CODEMEM_MAX_OBJECTS")
    if max_objects * chunk_mib != pool_mib:
        raise ValueError(
            f"object cap mismatch: {max_objects} * {chunk_mib} MiB != {pool_mib} MiB"
        )
    reserve_mib = parse_define_mib(backing_h, "SWITCH_HOST_RESERVE_BYTES")
    min_chunks = parse_define_int(backing_h, "SWITCH_BACKING_MIN_CHUNKS")
    stack_mib = parse_define_mib(m3_boot_h, "M3_GAME_STACK_BYTES")
    fb_mib = round((1280 * 720 * 4 * 2) / MIB, 2)
    return {
        "codemem_max_objects": max_objects,
        "backing_min_chunks": min_chunks,
        "chunk_mib": chunk_mib,
        "min_pool_mib": min_chunks * chunk_mib,
        "components_mib": _budget_components(pool_mib, stack_mib, fb_mib),
        "headroom_mib": _headroom(pool_mib, reserve_mib),
        "switch_limits_mib": {
            "applet_mode": "sem fonte (nao medido em hardware neste repo)",
            "title_takeover": "sem fonte (nao medido em hardware neste repo)",
        },
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--backing-config", type=Path, default=ROOT / "switch" / "platform" / "backing_config.h")
    parser.add_argument("--m3-boot-h", type=Path, default=ROOT / "switch" / "m3" / "src" / "m3_boot.h")
    args = parser.parse_args(argv)
    print(json.dumps(compute_budget(args.backing_config, args.m3_boot_h), indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
