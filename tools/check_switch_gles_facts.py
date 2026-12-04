"""Require explicit evidence classifications for the renderer spike."""
from pathlib import Path

adr = Path(__file__).resolve().parent.parent / "docs/adr/0005-switch-gles-bringup-facts.md"
if not adr.is_file():
    raise SystemExit("missing Switch GLES evidence ADR 0005")
content = adr.read_text()
for marker in ("VERIFIED", "INFERRED", "UNVERIFIED", "EMULATOR-ONLY", "spike, not playable"):
    if f"**{marker}**" not in content:
        raise SystemExit(f"ADR 0005 lacks evidence marker: {marker}")
print("Switch GLES facts labelled")
