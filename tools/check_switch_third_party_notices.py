"""Check that THIRD_PARTY_NOTICES.md covers all .gitmodules and Switch linked libraries."""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
NOTICES = REPO / "THIRD_PARTY_NOTICES.md"
GITMODULES = REPO / ".gitmodules"
MAKEFILE = REPO / "switch" / "Makefile"

REQUIRED_SWITCH_ENTRIES = (
    "libEGL",
    "libglapi",
    "libdrm_nouveau",
    "libGLESv2",
    "zlib",
    "libstdc++",
    "libnx",
    "Ryujinx",
    "devkitA64",
)


def main():
    text = NOTICES.read_text(encoding="utf-8", errors="replace").lower()
    missing = []
    gm_text = GITMODULES.read_text(encoding="utf-8", errors="replace")
    for match in re.finditer(r"path\s*=\s*reference/([^\s]+)", gm_text):
        sub = match.group(1).lower()
        if sub not in text:
            missing.append(f"submodule:{sub}")
    for entry in REQUIRED_SWITCH_ENTRIES:
        if entry.lower() not in text:
            missing.append(f"switch:{entry}")
    if missing:
        print(f"FAIL: missing entries in THIRD_PARTY_NOTICES.md: {', '.join(missing)}", file=sys.stderr)
        return 1
    print("switch third-party notices OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
