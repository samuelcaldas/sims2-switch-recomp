#!/usr/bin/env python3
"""Collect Switch hardware-run logs and NRO SHA-256 from a mounted SD card."""
from __future__ import annotations

import argparse
import hashlib
import shutil
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOG_NAMES = ("sims2-log.txt", "sims2-log.prev.txt", "sims2.log", "sims2-status.txt")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sd", required=True, type=Path, help="Mounted SD card root")
    parser.add_argument("--out", type=Path, default=None, help="Output folder (default tmp/switch-hw-logs/hw-run-<ts>)")
    return parser.parse_args(argv)


def _copy_logs(sims2_dir: Path, out_dir: Path) -> int:
    copied = 0
    for name in LOG_NAMES:
        src = sims2_dir / name
        if src.is_file():
            shutil.copy2(src, out_dir / name)
            copied += 1
    nro = sims2_dir / "sims2_m3.nro"
    if nro.is_file():
        (out_dir / "nro.sha256").write_text(f"{sha256_file(nro)}  sims2_m3.nro\n", encoding="utf-8")
    return copied


def _read_log_lines(out_dir: Path) -> list[str]:
    all_lines: list[str] = []
    for name in LOG_NAMES:
        p = out_dir / name
        if p.is_file():
            all_lines.extend(p.read_text(encoding="utf-8", errors="replace").splitlines())
    return all_lines


def _print_summary(all_lines: list[str]) -> None:
    first_match = lambda prefix: next((l for l in all_lines if prefix in l), f"{prefix}: (none)")
    svc_fails = [l for l in all_lines if "SVC_FAIL" in l]
    cm_probes = [l for l in all_lines if "SIMS2_CM_PROBE_" in l]
    last_marker = next((l for l in reversed(all_lines) if "SIMS2_SWITCH_" in l or "mprotect" in l), "(none)")
    print(f"BUILD:   {first_match('SIMS2_SWITCH_BUILD')}")
    print(f"ENV:     {first_match('SIMS2_SWITCH_ENV')}")
    print(f"MEM:     {first_match('SIMS2_SWITCH_MEM')}")
    print(f"SVC_FAIL({len(svc_fails)}): {svc_fails[0] if svc_fails else '(none)'}")
    for line in cm_probes:
        print(f"CM_PROBE: {line}")
    print(f"LAST:    {last_marker}")


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    sims2_dir = args.sd / "switch" / "sims2"
    if not sims2_dir.is_dir():
        print(f"FAIL: missing {sims2_dir}", file=sys.stderr)
        return 1
    out_dir = args.out or (ROOT / "tmp" / "switch-hw-logs" / f"hw-run-{datetime.now().strftime('%Y%m%d-%H%M%S')}")
    out_dir.mkdir(parents=True, exist_ok=True)
    copied = _copy_logs(sims2_dir, out_dir)
    print(f"OK: collected {copied} log(s) into {out_dir}")
    _print_summary(_read_log_lines(out_dir))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
