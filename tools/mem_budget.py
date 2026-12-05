#!/usr/bin/env python3
"""Reproducible memory budget breakdown for the Switch M3 NRO (parsed from C headers)."""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MIB = 1024 * 1024
HOST_MALLOC_LOG_MB = 839.0  # hw-run-20261204-223421 (android/host/iostat.c:107)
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


def compute_budget(backing_h: Path, m3_boot_h: Path) -> dict[str, object]:
    pool_mib = parse_define_mib(backing_h, "SWITCH_BACKING_POOL_BYTES")
    chunk_mib = parse_define_mib(backing_h, "SWITCH_CHUNK_BYTES")
    max_objects = parse_define_int(backing_h, "SWITCH_CODEMEM_MAX_OBJECTS")
    if max_objects * chunk_mib != pool_mib:
        raise ValueError(
            f"object cap mismatch: {max_objects} * {chunk_mib} MiB != {pool_mib} MiB"
        )
    stack_mib = parse_define_mib(m3_boot_h, "M3_GAME_STACK_BYTES")
    fb_mib = round((1280 * 720 * 4 * 2) / MIB, 2)
    return {
        "codemem_max_objects": max_objects,
        "chunk_mib": chunk_mib,
        "components_mib": _budget_components(pool_mib, stack_mib, fb_mib),
        "reading_sum_mib": round(pool_mib + HOST_MALLOC_LOG_MB + stack_mib + fb_mib, 2),
        "reading_already_included_mib": round(HOST_MALLOC_LOG_MB + stack_mib + fb_mib, 2),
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
