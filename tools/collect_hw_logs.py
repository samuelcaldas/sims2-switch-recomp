#!/usr/bin/env python3
"""Collect Switch hardware-run logs and NRO SHA-256 from a mounted SD card."""
from __future__ import annotations

import argparse
import hashlib
import re
import shutil
import sys
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# The launcher log rolls (switch/launcher/file_log.c): <log>.old.txt is the segment before <log>.txt, and the
# previous run's pair is <log>.prev.old.txt + <log>.prev.txt. Each run's segments are listed oldest first.
CURRENT_RUN_LOGS = ("sims2-log.old.txt", "sims2-log.txt")
LOG_NAMES = CURRENT_RUN_LOGS + ("sims2-log.prev.old.txt", "sims2-log.prev.txt", "sims2.log", "sims2-status.txt")
# Atmosphere writes AFE2 reports (fatal_errors/report_<tick>.bin) and text reports (fatal_reports/*.log) to the SD.
FATAL_REPORT_GLOBS = (("fatal_errors", "report_*.bin"), ("fatal_reports", "*.log"))
GUARD_MARKER = "SIMS2_SWITCH_IPC_GUARD"
GUARD_PATTERN = re.compile(r"SIMS2_SWITCH_IPC_GUARD tick=(\d+) bounced=(\d+) bytes=(\d+) refused=(\d+)")
REPORT_TICK_PATTERN = re.compile(r"report_([0-9a-fA-F]{16})\.bin$")
TICKS_PER_SECOND = 19_200_000  # armGetSystemTick(); the AFE2 report_identifier is the same counter
SAME_BOOT_WINDOW_SECONDS = 600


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


@dataclass(frozen=True)
class GuardLine:
    tick: int
    bounced: int
    bytes_bounced: int
    refused: int

    def seconds_since_boot(self) -> float:
        return self.tick / TICKS_PER_SECOND


def last_guard_line(lines: list[str]) -> GuardLine | None:
    """The last SIMS2_SWITCH_IPC_GUARD line of one run, in file order (ticks restart at every boot)."""
    for line in reversed(lines):
        match = GUARD_PATTERN.search(line)
        if match:
            tick, bounced, bytes_bounced, refused = (int(value) for value in match.groups())
            return GuardLine(tick, bounced, bytes_bounced, refused)
    return None


def report_tick(report: Path) -> int | None:
    match = REPORT_TICK_PATTERN.search(report.name)
    return int(match.group(1), 16) if match else None


def _copy_fatal_reports(sd_root: Path, out_dir: Path) -> list[Path]:
    copied: list[Path] = []
    for folder, pattern in FATAL_REPORT_GLOBS:
        for source in sorted((sd_root / "atmosphere" / folder).glob(pattern)):
            target = out_dir / "atmosphere" / folder / source.name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            copied.append(target)
    return copied


def _describe_guard(guard: GuardLine | None) -> str:
    if guard is None:
        return "(none: build without the guard, or [debug] log = false)"
    return (f"tick={guard.tick} ({guard.seconds_since_boot():.1f} s since boot) "
            f"bounced={guard.bounced} bytes={guard.bytes_bounced} refused={guard.refused}")


def _seconds_after_guard(report: Path, guard: GuardLine | None) -> float | None:
    tick = report_tick(report)
    if tick is None or guard is None:
        return None
    return (tick - guard.tick) / TICKS_PER_SECOND


def _from_this_boot(report: Path, guard: GuardLine | None) -> bool:
    """Ticks restart at every boot, so only a report shortly after the last GUARD line can be this run's."""
    delta = _seconds_after_guard(report, guard)
    return delta is not None and 0 <= delta <= SAME_BOOT_WINDOW_SECONDS


def _describe_report_timing(report: Path, guard: GuardLine | None) -> str:
    tick = report_tick(report)
    if tick is None:
        return "no tick in the file name; not used for READING"
    since_boot = f"tick={tick} ({tick / TICKS_PER_SECOND:.1f} s since boot)"
    delta = _seconds_after_guard(report, guard)
    if delta is None:
        return since_boot
    if not _from_this_boot(report, guard):
        return f"{since_boot}; {delta:+.1f} s vs the last GUARD line: likely another boot, probably not this run"
    return f"{since_boot}; {delta:+.1f} s after the last GUARD line"


def _describe_fatal(reports: list[Path], guard: GuardLine | None) -> list[str]:
    if not reports:
        return ["FATAL:   (none collected)"]
    stamp = lambda report: datetime.fromtimestamp(report.stat().st_mtime).strftime("%Y-%m-%d %H:%M:%S")
    return [f"FATAL:   {report.name} | mtime {stamp(report)} | {_describe_report_timing(report, guard)}"
            for report in reports]


def _reading(guard: GuardLine | None, reports: list[Path]) -> str:
    """The row of the verdict table in docs/sot/switch.md ("IPC buffer guard"); the console verdict is the owner's.

    Only a report from this boot counts: an old report left on the SD, or a text report without a tick, is ignored."""
    if guard is None:
        return "no guard line: nothing to read"
    counted = [report for report in reports if _from_this_boot(report, guard)]
    skipped = len(reports) - len(counted)
    note = f" [{skipped} collected report{'s' if skipped != 1 else ''} ignored: another boot or no tick]" if skipped else ""
    return _table_row(guard, bool(counted)) + note


def _table_row(guard: GuardLine, fatal: bool) -> str:
    if guard.bounced > 0 and fatal:
        return "bounced>0 and a fatal report: the guard ran and the abort remains; window I/O is not the (only) trigger"
    if fatal:
        return "bounced=0 and a fatal report: died before any window I/O; refuted for this run"
    if guard.bounced > 0:
        return "bounced>0, no fatal report of this boot: supports the cause (confirm the console showed no ams.mitm fatal screen)"
    return "bounced=0, no fatal report of this boot: inconclusive (no window I/O yet)"


def _print_guard_summary(lines: list[str], reports: list[Path]) -> None:
    guard = last_guard_line(lines)
    print(f"GUARD:   {_describe_guard(guard)}")
    for line in _describe_fatal(reports, guard):
        print(line)
    print(f"READING: {_reading(guard, reports)}")


def _read_log_lines(out_dir: Path, names: tuple[str, ...] = LOG_NAMES) -> list[str]:
    all_lines: list[str] = []
    for name in names:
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
    reports = _copy_fatal_reports(args.sd, out_dir)
    print(f"OK: collected {copied} log(s) and {len(reports)} fatal report(s) into {out_dir}")
    _print_summary(_read_log_lines(out_dir))
    _print_guard_summary(_read_log_lines(out_dir, CURRENT_RUN_LOGS), reports)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
