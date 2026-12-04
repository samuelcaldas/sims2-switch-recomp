#!/usr/bin/env python3
"""Verify cited evidence paths in docs/sot/switch-claims-matrix.md and HARDWARE gate rules."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MATRIX = ROOT / "docs" / "sot" / "switch-claims-matrix.md"
GATE_RESULTS = ROOT / "docs" / "sot" / "switch-hardware-gate-results.md"
PATH_RE = re.compile(r"`((?:tools|docs|switch|android)/[^`\s]+\.[a-z0-9]+)`")
ALLOWED_STATUSES = {"VERIFIED", "UNVERIFIED", "NOT RUN", "PENDING OWNER"}
REQUIRED_NON_VERIFIED = {"UNVERIFIED", "NOT RUN", "PENDING OWNER"}


def has_real_hardware_run() -> bool:
    if not GATE_RESULTS.is_file():
        return False
    text = GATE_RESULTS.read_text(encoding="utf-8")
    return "## Console Run" in text and "<sha256>" not in text


def main() -> int:
    if not MATRIX.is_file():
        print(f"FAIL: missing {MATRIX.relative_to(ROOT)}", file=sys.stderr)
        return 1
    lines = MATRIX.read_text(encoding="utf-8").splitlines()
    checked_paths = 0
    seen_statuses: set[str] = set()
    hardware_ok = has_real_hardware_run()
    for lineno, line in enumerate(lines, 1):
        if not line.startswith("|") or line.startswith("| ---") or line.startswith("| :---") or line.startswith("| afirmacao"):
            continue
        cols = [c.strip() for c in line.strip("|").split("|")]
        if len(cols) < 5:
            continue
        _, scope, status, evidence, _ = cols[:5]
        if status not in ALLOWED_STATUSES:
            print(f"FAIL: line {lineno}: invalid status {status!r}", file=sys.stderr)
            return 1
        seen_statuses.add(status)
        if scope == "HARDWARE" and status == "VERIFIED" and not hardware_ok:
            print(f"FAIL: line {lineno}: HARDWARE cannot be VERIFIED without real run in {GATE_RESULTS.name}", file=sys.stderr)
            return 1
        for rel in PATH_RE.findall(evidence):
            if not (ROOT / rel).exists():
                print(f"FAIL: line {lineno}: cited path does not exist: {rel}", file=sys.stderr)
                return 1
            checked_paths += 1
    missing = REQUIRED_NON_VERIFIED - seen_statuses
    if missing:
        print(f"FAIL: matrix missing required non-verified statuses: {sorted(missing)}", file=sys.stderr)
        return 1
    print(f"PASS: check_switch_claims_matrix ({checked_paths} paths verified, hardware_run={hardware_ok})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
