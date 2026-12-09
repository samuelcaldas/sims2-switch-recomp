"""Report whether a Switch run (emulator or console) replaced files over existing ones (E15).

Purpose:
    Reads the log lines that android/host/files.c writes for saves through void_rename_replace and the files left in
    the userdata folder, and gives one verdict. PASS needs: registry.txt larger than --min-registry-bytes, no
    registry.txt.tmp and no registry.txt.replace-old, at least one "[files] rename replaced an existing file" line, no
    "[files] rename ... failed" line, and, when the MoveFileEx self-test ran (userdata/rename_selftest), 3 of 3 cases.
    The log's own size, mtime and first line are printed so a stale log cannot pass for this run's.

Inputs:
    --log PATH            log file to scan (repeat for sims2.log and sims2-log.txt)
    --userdata DIR        the run's userdata folder (registry.txt, Temp/)
    --prev-log PATH       optional sims2-log.prev.txt: its first line shows whether the log rotation replaced it
    --label NAME          report name (a job id or run folder), used for the output file
    --min-registry-bytes  smallest registry.txt that counts as saved by this build (default 275: the stale one is 274 B)

Environment: none.
Output: tmp/rename_replace_run_report/<label>.txt under the repo root (path printed at the end); exit 0 on PASS, 1 on
FAIL, 2 on bad arguments.

Example:
    python3 tools/rename_replace_run_report.py --label 20261208-205128-729f12 \
        --log build/emulator-sdcard/switch/sims2/userdata/sims2.log \
        --userdata build/emulator-sdcard/switch/sims2/userdata
"""
import argparse
import pathlib
import re
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPLACED = re.compile(r"\[files\] rename replaced an existing file: (.*)")
FAILED = re.compile(r"\[files\] rename .* failed: errno=")
RECOVERY = re.compile(r"\[files\] rename recovery ")
REFUSED = re.compile(r"\[files\] MoveFileEx replace refused")
SELFTEST_CASE = re.compile(r"\[files\] rename selftest (?!:)(.*) -> (PASS|FAIL)")
SELFTEST_SUMMARY = re.compile(r"\[files\] rename selftest: (\d+) of 3 cases passed")


def describe_log(path):
    """Size, local mtime and first line of a log, so the reader can tell it is this run's."""
    stat = path.stat()
    with open(path, encoding="utf-8", errors="replace") as stream:
        first = stream.readline().rstrip("\n")
    stamp = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(stat.st_mtime))
    return "%s: %d bytes, mtime %s, first line: %s" % (path, stat.st_size, stamp, first[:160])


def scan_logs(paths):
    """Matching lines per kind, from every log given."""
    found = {"replaced": [], "failed": [], "recovery": [], "refused": [], "cases": [], "summary": []}
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as stream:
            for line in stream:
                text = line.rstrip("\n")
                for key, pattern in (("replaced", REPLACED), ("failed", FAILED), ("recovery", RECOVERY),
                                     ("refused", REFUSED), ("cases", SELFTEST_CASE), ("summary", SELFTEST_SUMMARY)):
                    if pattern.search(text):
                        found[key].append(text)
    return found


def userdata_facts(folder):
    """registry.txt size and the leftovers a failed or cut-short replace would leave."""
    registry = folder / "registry.txt"
    return {
        "registry_bytes": registry.stat().st_size if registry.is_file() else -1,
        "tmp_left": (folder / "registry.txt.tmp").exists(),
        "aside_left": (folder / "registry.txt.replace-old").exists(),
        "selftest_flag": (folder / "rename_selftest").exists(),
        "selftest_files_left": sorted(p.name for p in (folder / "Temp").glob("void_rename_selftest_*")),
    }


def verdict(found, facts, min_registry):
    """FAIL reasons; an empty list is a PASS."""
    reasons = []
    if facts["registry_bytes"] < min_registry:
        reasons.append("registry.txt is %d bytes (want at least %d)" % (facts["registry_bytes"], min_registry))
    if facts["tmp_left"]:
        reasons.append("registry.txt.tmp is still there")
    if facts["aside_left"]:
        reasons.append("registry.txt.replace-old is still there")
    if not found["replaced"]:
        reasons.append("no 'rename replaced an existing file' line")
    if found["failed"]:
        reasons.append("%d rename failure line(s)" % len(found["failed"]))
    if facts["selftest_flag"] or found["cases"]:
        passed = [line for line in found["summary"] if "3 of 3 cases passed" in line]
        if not passed:
            reasons.append("the MoveFileEx self-test did not report 3 of 3")
        if facts["selftest_files_left"]:
            reasons.append("self-test files left: %s" % ", ".join(facts["selftest_files_left"]))
    return reasons


def write_report(out, logs, prev_log, found, facts, reasons):
    for path in logs:
        out.write("log " + describe_log(path) + "\n")
    if prev_log:
        out.write("prev log " + describe_log(prev_log) + "\n")
    out.write("userdata: registry.txt=%d B, .tmp left=%s, .replace-old left=%s, selftest flag=%s\n" % (
        facts["registry_bytes"], facts["tmp_left"], facts["aside_left"], facts["selftest_flag"]))
    for key in ("cases", "summary", "replaced", "failed", "recovery", "refused"):
        out.write("%s: %d line(s)\n" % (key, len(found[key])))
        for line in found[key][:20]:
            out.write("    " + line + "\n")
    out.write("verdict: %s\n" % ("PASS" if not reasons else "FAIL"))
    for reason in reasons:
        out.write("    " + reason + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--log", action="append", required=True, type=pathlib.Path)
    parser.add_argument("--userdata", required=True, type=pathlib.Path)
    parser.add_argument("--prev-log", type=pathlib.Path)
    parser.add_argument("--label", required=True)
    parser.add_argument("--min-registry-bytes", type=int, default=275)
    args = parser.parse_args()
    missing = [str(p) for p in args.log + ([args.prev_log] if args.prev_log else []) if not p.is_file()]
    if missing or not args.userdata.is_dir():
        print("missing input: %s" % ", ".join(missing + ([] if args.userdata.is_dir() else [str(args.userdata)])))
        return 2
    found = scan_logs(args.log)
    facts = userdata_facts(args.userdata)
    reasons = verdict(found, facts, args.min_registry_bytes)
    out_path = ROOT / "tmp" / "rename_replace_run_report" / ("%s.txt" % args.label)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as out:
        write_report(out, args.log, args.prev_log, found, facts, reasons)
    print(out_path.read_text(encoding="utf-8"), end="")
    print(out_path)
    return 0 if not reasons else 1


if __name__ == "__main__":
    sys.exit(main())
