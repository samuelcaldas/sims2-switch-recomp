"""Check that the Switch M3 facts ADR exists, is complete and agrees with the sources."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ADR = ROOT / "docs" / "adr" / "0004-switch-m3-host-runtime-facts.md"
ADR_INDEX = ROOT / "docs" / "adr" / "README.md"
ADR_REQUIRED = ("EMULATOR-ONLY", "VERIFIED-SRC", "VERIFIED-RECON", "INFERRED", "UNVERIFIED",
                "Contract conformance", "chunk", "APPROVED (2026-12-04)", "Future goal", "NOT RUN",
                "Compile sweep", "Generated build", "Link results", "Early feasibility",
                "Semantic decisions", "Memory budget", "Probe results (EMULATOR-ONLY)",
                "Emulator results (EMULATOR-ONLY)", "Unverified before M3 is reached")
FACT_COUNT = 28
SOURCE_FACTS = (
    ("switch/platform/svc_port_libnx.c", "svcCreateCodeMemory"),
    ("android/host/pe.c", "0x503BF839u"),
    ("android/host/pe.c", "0x63A7E008u"),
    ("android/host/main.c", "void_call_guest(entry"),
    ("reference/libnx/nx/source/runtime/init.c", "fsdevMountSdmc"),
    ("tools/build_android.py", "def override_source("),
)
PROBE_KEYS = ("sdmc_exe_size", "sdmc_dll_size", "userdata_writable", "sdmc_opendir",
              "sdmc_join_stat", "sdmc_fopen_write", "code_memory_handles", "chunk_map",
              "pthread_stack_depth_mib", "tls_pthread", "tls_libnx", "thread_null_stack_rc",
              "thread_null_stack_sz", "pthread_symbols")
PROBE_HEADING = "## Probe results (EMULATOR-ONLY)"
EMULATOR_HEADING = "## Emulator results (EMULATOR-ONLY)"
EMULATOR_RUNS = ("run1", "run2", "run3")
STOP_REASONS = ("unimplemented-import", "trap", "exception", "first-file-open", "guest-exit",
                "host-stage-failed", "renderer-failed", "fatal")
# Gate ruling 2026-12-04 (spec "Ruling: first-present gate"): every run must print the first-present line;
# a run that presented and then stopped records its STOP line, one that did not stop records "none".
FIRST_PRESENT = r"SIMS2_SWITCH_FIRST_PRESENT frame=1"
NO_STOP = "none"
MIN_STACK_BYTES = 64 * 1024 * 1024 - 64 * 1024
ROW_COLUMNS = ("run", "exit", "sha", "entry", "stage", "stop", "present", "imports", "thread", "backing")
INDEX_LINK = "0004-switch-m3-host-runtime-facts.md"


def read_required(path):
    assert path.is_file(), "missing " + str(path.relative_to(ROOT))
    return path.read_text(encoding="utf-8")


def check_adr(text):
    missing = [needle for needle in ADR_REQUIRED if needle not in text]
    assert not missing, "ADR 0004 lacks: " + ", ".join(missing)
    for number in range(1, FACT_COUNT + 1):
        row = re.compile(r"^\| %d \|" % number, re.MULTILINE)
        assert row.search(text), "ADR 0004 lacks fact row %d" % number


def probe_section(text):
    start = text.index(PROBE_HEADING) + len(PROBE_HEADING)
    following = text.find("\n## ", start)
    return text[start:following if following >= 0 else len(text)]


def check_probe_results(text):
    section = probe_section(text)
    assert "NOT RUN" not in section, "probe results are NOT RUN"
    for key in PROBE_KEYS:
        row = re.compile(r"^\| `PROBE3 %s` \| -?\d+ \|" % key, re.MULTILINE)
        assert row.search(section), "probe results lack a value for " + key


def emulator_section(text):
    assert EMULATOR_HEADING in text, "ADR 0004 lacks the emulator results section"
    start = text.index(EMULATOR_HEADING) + len(EMULATOR_HEADING)
    following = text.find("\n## ", start)
    return text[start:following if following >= 0 else len(text)]


def emulator_rows(section):
    rows = {}
    for line in section.splitlines():
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        if line.startswith("|") and cells[0].strip("`") in EMULATOR_RUNS:
            rows[cells[0].strip("`")] = cells
    missing = [run for run in EMULATOR_RUNS if run not in rows]
    assert not missing, "emulator results lack rows: " + ", ".join(missing)
    return rows


def check_emulator_row(run, cells):
    assert len(cells) == len(ROW_COLUMNS), "%s: expected %d cells" % (run, len(ROW_COLUMNS))
    row = dict(zip(ROW_COLUMNS, (cell.strip("`") for cell in cells)))
    for name, value in row.items():
        assert value, "%s: empty %s cell" % (run, name)
        assert "NOT RUN" not in value and "NOT REACHED" not in value, "%s: %s is %s" % (run, name, value)
    assert re.fullmatch(r"0", row["exit"]), "%s: exit code is not 0" % run
    assert re.fullmatch(r"[0-9a-f]{64}", row["sha"]), "%s: NRO SHA-256 missing" % run
    assert re.fullmatch(r"SIMS2_SWITCH_GUEST_ENTRY 0x[0-9a-fA-F]{8}", row["entry"]), "%s: no GUEST_ENTRY" % run
    assert re.fullmatch(r"\d+", row["imports"]), "%s: import count is not an integer" % run
    stack = re.fullmatch(r"SIMS2_SWITCH_GAME_THREAD stack_sz=(\d+)", row["thread"])
    assert stack, "%s: no GAME_THREAD line" % run
    assert int(stack.group(1)) >= MIN_STACK_BYTES, "%s: game thread stack too small" % run
    assert re.fullmatch(r"SIMS2_SWITCH_BACKING live=\d+ peak=\d+", row["backing"]), "%s: no BACKING line" % run
    assert re.fullmatch(FIRST_PRESENT, row["present"]), "%s: no SIMS2_SWITCH_FIRST_PRESENT line" % run
    if row["stop"] == NO_STOP:
        return row
    reason = re.fullmatch(r"SIMS2_SWITCH_STOP (\S+)( .*)?", row["stop"])
    assert reason and reason.group(1) in STOP_REASONS, "%s: STOP line has no spec reason" % run
    return row


def check_emulator_results(text):
    rows = emulator_rows(emulator_section(text))
    parsed = [check_emulator_row(run, rows[run]) for run in EMULATOR_RUNS]
    assert len({row["stop"] for row in parsed}) == 1, "STOP lines differ between runs (non-deterministic)"


def check_source_facts():
    for relative, needle in SOURCE_FACTS:
        assert needle in read_required(ROOT / relative), "%s lacks %s" % (relative, needle)


def main():
    check_adr(read_required(ADR))
    check_probe_results(read_required(ADR))
    check_emulator_results(read_required(ADR))
    check_source_facts()
    assert INDEX_LINK in read_required(ADR_INDEX), "docs/adr/README.md lacks " + INDEX_LINK
    print("switch m3 facts OK")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        print("FAIL: %s" % error)
        sys.exit(1)
