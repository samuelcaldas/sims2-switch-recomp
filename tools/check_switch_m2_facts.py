"""Check that ADR 0002 (M2 window facts) agrees with the pinned libnx headers."""
import json
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ADR = ROOT / "docs" / "adr" / "0002-switch-m2-window-facts.md"
LIBNX = ROOT / "reference" / "libnx"
VIRTMEM_HEADER = LIBNX / "nx" / "include" / "switch" / "kernel" / "virtmem.h"
SVC_HEADER = LIBNX / "nx" / "include" / "switch" / "kernel" / "svc.h"
ADR_REQUIRED = ("virtmemAddReservation", "svcMapPhysicalMemory", "svcUnmapPhysicalMemory",
                "SystemResourceSizeTotal", "VERIFIED", "INFERRED", "UNVERIFIED",
                "Contract conformance", "decommit then recommit")


def read_text(path):
    assert path.is_file(), "missing " + str(path.relative_to(ROOT))
    return path.read_text(encoding="utf-8", errors="replace")


def check_adr():
    text = read_text(ADR)
    missing = [needle for needle in ADR_REQUIRED if needle not in text]
    assert not missing, "ADR 0002 lacks: " + ", ".join(missing)


EMULATOR_HEADING = "Emulator results (EMULATOR-ONLY)"
ROW_NAMES = ("run1", "run2", "run3", "soak")
MIN_HEARTBEATS = 162
CHECKSUM_PATTERN = re.compile(r"SIMS2_SWITCH_WINDOW_OK [0-9a-f]{16}\b")
SOAK_PATTERN = re.compile(r"PASS\b.*?\b(\d+)\s+heartbeats?")


def emulator_rows(text):
    assert EMULATOR_HEADING in text, "ADR 0002 lacks heading: " + EMULATOR_HEADING
    section = text.split(EMULATOR_HEADING, 1)[1]
    rows = [[cell.strip() for cell in line.strip().strip("|").split("|")]
            for line in section.splitlines() if line.startswith("|")]
    return [row for row in rows if row and row[0] in ROW_NAMES]


def check_row_exit_code(row):
    assert len(row) == 3, "row %s needs 3 cells (name, exit code, result)" % row[0]
    assert re.fullmatch(r"[0-4]", row[1]), "row %s: no real exit code (%r)" % (row[0], row[1])
    assert row[1] == "0", "row %s: exit code %s is not 0" % (row[0], row[1])


def check_row_result(row):
    if row[0] != "soak":
        assert CHECKSUM_PATTERN.search(row[2]), "row %s: no window checksum line" % row[0]
        return
    match = SOAK_PATTERN.search(row[2])
    assert match, "row soak: needs PASS and a heartbeat count"
    assert int(match.group(1)) >= MIN_HEARTBEATS, "row soak: fewer than %d heartbeats" % MIN_HEARTBEATS


def check_emulator_results(text):
    rows = emulator_rows(text)
    assert [row[0] for row in rows] == list(ROW_NAMES), "emulator results need exactly rows " + ", ".join(ROW_NAMES)
    for row in rows:
        check_row_exit_code(row)
        check_row_result(row)


def check_emulator_section():
    check_emulator_results(read_text(ADR))


def check_virtmem_header():
    assert "virtmemAddReservation" in read_text(VIRTMEM_HEADER), "virtmem.h lacks virtmemAddReservation"
    offenders = [str(path.relative_to(ROOT)) for path in (LIBNX / "nx").rglob("*")
                 if path.is_file() and b"virtmemReserve" in path.read_bytes()]
    assert not offenders, "virtmemReserve found in: " + ", ".join(offenders)


def check_svc_header():
    text = read_text(SVC_HEADER)
    for name in ("svcMapPhysicalMemory", "svcUnmapPhysicalMemory"):
        assert name in text, "svc.h lacks " + name


def check_libnx_pin():
    pinned = json.loads(read_text(ROOT / "dependencies.json"))["libnx"]["revision"]
    result = subprocess.run(["git", "-C", str(LIBNX), "rev-parse", "HEAD"],
                            capture_output=True, text=True, check=True)
    assert result.stdout.strip() == pinned, "libnx HEAD %s != pinned %s" % (result.stdout.strip(), pinned)


GOOD_ROWS = "\n".join("| run%d | 0 | SIMS2_SWITCH_WINDOW_OK 0123456789abcdef |" % n for n in (1, 2, 3))
GOOD_SOAK = "| soak | 0 | PASS 170 heartbeats |"


def fixture(rows):
    return "## " + EMULATOR_HEADING + "\n\n| Run | Exit | Result |\n|---|---|---|\n" + rows + "\n"


class EmulatorResultTests(unittest.TestCase):
    def test_four_complete_rows_pass(self):
        check_emulator_results(fixture(GOOD_ROWS + "\n" + GOOD_SOAK))

    def test_not_run_row_fails(self):
        rows = GOOD_ROWS.replace("| 0 | SIMS2_SWITCH_WINDOW_OK 0123456789abcdef |", "| NOT RUN (keys not supplied) | NOT RUN (keys not supplied) |", 1)
        with self.assertRaises(AssertionError):
            check_emulator_results(fixture(rows + "\n" + GOOD_SOAK))

    def test_row_without_exit_code_fails(self):
        rows = GOOD_ROWS.replace("| run1 | 0 |", "| run1 |  |")
        with self.assertRaises(AssertionError):
            check_emulator_results(fixture(rows + "\n" + GOOD_SOAK))

    def test_soak_with_100_heartbeats_fails(self):
        with self.assertRaises(AssertionError):
            check_emulator_results(fixture(GOOD_ROWS + "\n| soak | 0 | PASS 100 heartbeats |"))

    def test_missing_section_fails(self):
        with self.assertRaises(AssertionError):
            check_emulator_results("no section")


def run_fixture_tests():
    result = unittest.TextTestRunner(stream=open("/dev/null", "w")).run(
        unittest.defaultTestLoader.loadTestsFromTestCase(EmulatorResultTests))
    assert result.wasSuccessful(), "emulator-result fixture tests failed"


def main():
    run_fixture_tests()
    for check in (check_adr, check_emulator_section, check_virtmem_header, check_svc_header, check_libnx_pin):
        check()
    print("switch m2 facts OK")


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, subprocess.CalledProcessError, KeyError, ValueError) as error:
        print("FAIL: %s" % error)
        sys.exit(1)
