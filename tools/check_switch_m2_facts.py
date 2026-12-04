"""Check that ADR 0002 (M2 window facts) agrees with the pinned libnx headers."""
import json
import subprocess
import sys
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


def main():
    for check in (check_adr, check_virtmem_header, check_svc_header, check_libnx_pin):
        check()
    print("switch m2 facts OK")


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, subprocess.CalledProcessError, KeyError, ValueError) as error:
        print("FAIL: %s" % error)
        sys.exit(1)
