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


def check_source_facts():
    for relative, needle in SOURCE_FACTS:
        assert needle in read_required(ROOT / relative), "%s lacks %s" % (relative, needle)


def main():
    check_adr(read_required(ADR))
    check_probe_results(read_required(ADR))
    check_source_facts()
    assert INDEX_LINK in read_required(ADR_INDEX), "docs/adr/README.md lacks " + INDEX_LINK
    print("switch m3 facts OK")


if __name__ == "__main__":
    try:
        main()
    except AssertionError as error:
        print("FAIL: %s" % error)
        sys.exit(1)
