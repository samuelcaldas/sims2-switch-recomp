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


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sd", required=True, type=Path, help="Mounted SD card root")
    parser.add_argument("--out", type=Path, default=None, help="Output folder (default tmp/switch-hw-logs/hw-run-<ts>)")
    args = parser.parse_args(argv)

    sims2_dir = args.sd / "switch" / "sims2"
    if not sims2_dir.is_dir():
        print(f"FAIL: missing {sims2_dir}", file=sys.stderr)
        return 1

    out_dir = args.out or (ROOT / "tmp" / "switch-hw-logs" / f"hw-run-{datetime.now().strftime('%Y%m%d-%H%M%S')}")
    out_dir.mkdir(parents=True, exist_ok=True)

    copied = 0
    for name in LOG_NAMES:
        src = sims2_dir / name
        if src.is_file():
            shutil.copy2(src, out_dir / name)
            copied += 1

    nro = sims2_dir / "sims2_m3.nro"
    if nro.is_file():
        (out_dir / "nro.sha256").write_text(f"{sha256_file(nro)}  sims2_m3.nro\n", encoding="utf-8")

    print(f"OK: collected {copied} log(s) into {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
