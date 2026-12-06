"""Result parsers: turn a job's exit code and log into a verdict plus a small summary."""
import hashlib
import re
from dataclasses import dataclass, field
from pathlib import Path

TAIL_LINES = 10
TABLE_ROW = re.compile(r"^(\S+\.py)\s+(PASS|FAIL|SKIPPED)\s*(.*)$")
COUNTS_LINE = re.compile(r"passed=(\d+) failed=(\d+) skipped=(\d+)")
TAG = re.compile(r"SIMS2_SWITCH_([A-Z0-9_]+)")
LINE_START = re.compile(r"SIMS2_SWITCH_.*$")
HEARTBEAT = re.compile(r"SIMS2_SWITCH_HEARTBEAT \d+\s*$")
CHECKSUM = re.compile(r"SIMS2_SWITCH_\w*_OK \S+")
TOTAL_LINE = re.compile(r"total: (\d+) files, (\d+) cache hit, (\d+) miss, \.text (\d+) B, elapsed ([\d.]+)s")
RUNTIME_SUMMARY = re.compile(r"mojoshader patch applied: (?:True|False); files (\d+), pass (\d+), fail (\d+)")
RUNNER_REASONS = {2: "invalid-input", 3: "emulator-timeout", 4: "no-marker-or-soak-failed"}
DIGEST_TAGS = {"IMPORT": "last_import", "HOST_STAGE": "last_host_stage",
               "PROGRESS": "last_progress", "TRACE": "last_trace", "PRESENT": "last_present"}


@dataclass
class Outcome:
    verdict: str
    reason: str
    summary: dict = field(default_factory=dict)


def read_lines(path):
    if path is None or not Path(path).is_file():
        return []
    with open(path, errors="replace") as stream:
        return [line.rstrip("\n") for line in stream]


def tail(lines):
    return [line for line in lines if line.strip()][-TAIL_LINES:]


def parse_check_all(lines):
    """Per-check table, counts and red list from tools/check_switch_all.py output."""
    rows = [dict(zip(("name", "status", "detail"), match.groups()))
            for match in map(TABLE_ROW.match, lines) if match]
    counts = next((COUNTS_LINE.search(line) for line in lines if COUNTS_LINE.search(line)), None)
    figures = dict(zip(("passed", "failed", "skipped"), map(int, counts.groups()))) if counts else {}
    return {"checks": rows, "counts": figures, "matched": bool(rows and counts),
            "red": [row["name"] for row in rows if row["status"] == "FAIL"],
            "skipped": [row["name"] for row in rows if row["status"] == "SKIPPED"]}


def first_tag_line(lines):
    return next((LINE_START.search(line).group(0) for line in lines if LINE_START.search(line)), None)


def last_matching(lines, tag):
    found = [LINE_START.search(line).group(0) for line in lines if line_tag(line) == tag]
    return found[-1] if found else None


def line_tag(line):
    match = TAG.search(line)
    return match.group(1) if match else None


def parse_emulator_log(lines):
    """Digest of an emulator log: milestones and counts, never the raw lines."""
    tagged = [line for line in lines if TAG.search(line)]
    counts = {}
    for line in tagged:
        counts[line_tag(line)] = counts.get(line_tag(line), 0) + 1
    digest = {"first": LINE_START.search(tagged[0]).group(0) if tagged else None,
              "last": LINE_START.search(tagged[-1]).group(0) if tagged else None,
              "stop": last_matching(lines, "STOP"), "tag_counts": counts,
              "presents": [LINE_START.search(line).group(0) for line in tagged if line_tag(line) == "PRESENT"][-16:],
              "frame_stats": [LINE_START.search(line).group(0) for line in tagged if line_tag(line) == "FRAME_STATS"][-5:],
              "heartbeats": sum(1 for line in lines if HEARTBEAT.search(line)),
              "checksums": [CHECKSUM.search(line).group(0) for line in lines if CHECKSUM.search(line)]}
    for tag, name in DIGEST_TAGS.items():
        digest[name] = last_matching(lines, tag)
    return digest


def sha256_of(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def failure(reason, lines, **extra):
    return Outcome("fail", reason, {"tail": tail(lines), **extra})


def parse_check(job, exit_code, lines, extra):
    if exit_code == 0 and lines and lines[0].startswith("SKIPPED"):
        return Outcome("not_run", "skipped", {"detail": lines[0]})
    if exit_code != 0:
        return failure("exit-%d" % exit_code, lines)
    return Outcome("pass", "ok", {"last_line": tail(lines)[-1] if tail(lines) else ""})


def parse_check_all_job(job, exit_code, lines, extra):
    summary = parse_check_all(lines)
    if exit_code != 0:
        return Outcome("fail", "checks-failed" if summary["red"] else "exit-%d" % exit_code,
                       {**summary, "tail": tail(lines)})
    reason = "pass-with-skipped" if summary["skipped"] else "ok"
    return Outcome("pass", reason, summary)


def parse_build_nro(job, exit_code, lines, extra):
    if exit_code != 0:
        return failure("build-error", lines)
    nro = Path(extra["nro"])
    if not nro.is_file():
        return failure("missing-output", lines, expected=str(nro.name))
    st = nro.stat()
    start_ts = extra.get("start_ts")
    if start_ts is not None and st.st_mtime < start_ts:
        return failure("stale-output", lines, expected=str(nro.name), mtime=st.st_mtime, start_ts=start_ts)
    return Outcome("pass", "ok", {"nro": extra["nro_display"], "size": st.st_size,
                                  "sha256": sha256_of(nro), "mtime": st.st_mtime})


def parse_build_runtime(job, exit_code, lines, extra):
    if job["args"]["target"] != "compile":
        return parse_build_nro(job, exit_code, lines, extra)
    if exit_code != 0:
        return failure("compile-error", lines)
    match = next((RUNTIME_SUMMARY.search(line) for line in lines if RUNTIME_SUMMARY.search(line)), None)
    if not match:
        return failure("compile-summary-missing", lines)
    files, passed, failed = map(int, match.groups())
    summary = {"files": files, "passed": passed, "failed": failed, "tail": tail(lines)}
    if failed:
        return Outcome("fail", "compile-errors", summary)
    return Outcome("pass", "compile-clean", summary)


def _report_mtime(extra, lines):
    rep = Path(extra["undefined_report"]) if extra.get("undefined_report") else None
    if rep is None or not rep.is_file():
        return None, None
    mtime = rep.stat().st_mtime
    start_ts = extra.get("start_ts")
    if start_ts is not None and mtime < start_ts:
        return None, failure("stale-output", lines, expected=rep.name, mtime=mtime, start_ts=start_ts)
    return mtime, None


def parse_build_generated(job, exit_code, lines, extra):
    if exit_code != 0:
        return failure("build-error", lines)
    total = next((TOTAL_LINE.search(line) for line in lines if TOTAL_LINE.search(line)), None)
    figures = dict(zip(("objects", "cache_hits", "cache_misses", "text_bytes", "seconds"),
                       map(float, total.groups()))) if total else {}
    symbols = undefined_symbols(extra.get("undefined_report"))
    mtime, stale = _report_mtime(extra, lines)
    if stale is not None:
        return stale
    return Outcome("pass", "ok", {**figures, "undefined_symbols": len(symbols),
                                  "undefined_sample": symbols[:20], "matched": bool(total),
                                  **({"mtime": mtime} if mtime is not None else {})})


def undefined_symbols(path):
    names = {line.strip() for line in read_lines(path) if line.strip() and not line.startswith("#")}
    return sorted(names)


def parse_emulator(job, exit_code, lines, extra):
    digest = parse_emulator_log(read_lines(extra.get("emulator_log")))
    summary = {"runner_exit_code": exit_code, "marker_found": exit_code == 0,
               "heartbeats": digest["heartbeats"], "milestones": digest,
               "runner_verdict": tail(lines)[-1] if tail(lines) else ""}
    if exit_code == 0:
        return Outcome("pass", "marker-found", summary)
    return Outcome("fail", RUNNER_REASONS.get(exit_code, "exit-%d" % exit_code), summary)


def parse_docs(job, exit_code, lines, extra):
    if exit_code == 0:
        return Outcome("pass", "ok", {"output": tail(lines)[-1] if tail(lines) else ""})
    return failure("docs-check-failed", lines)


PARSERS = {"check": parse_check, "check_all": parse_check_all_job, "build_nro": parse_build_nro,
           "build_runtime": parse_build_runtime, "build_generated": parse_build_generated,
           "emulator": parse_emulator, "docs_check": parse_docs}


def parse_outcome(kind, job, exit_code, log_path, extra):
    """Run the parser registered for `kind` on the job's log."""
    return PARSERS[kind](job, exit_code, read_lines(log_path), extra)
