"""Stage a Nintendo Switch SD card skeleton for the hardware gate (never touches real SD)."""
import argparse
import hashlib
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INI_SOURCE = ROOT / "switch" / "launcher" / "ini_parse.c"
STRING_LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')

README_TEXT = """\
The Sims 2 Switch Hardware Gate Staging Kit (spike, not playable)
================================================================
1. Copy the switch/sims2 folder of this staging tree to the root of your exFAT SD
   card, so sdmc:/switch/sims2/sims2_m3.nro exists.
2. Put your own stored game ZIP at sdmc:/switch/sims2/game.zip and its index at
   sdmc:/switch/sims2/game/game.zmi (build it with
   python3 -I tools/build_switch_zip_index.py --zip <ZIP> --out <DIR>/game.zmi).
   Put Sims2EP9.exe and ijl15.dll where docs/sot/switch.md says.
3. sims2.ini here already has data = zip; edit it only if you know why.
4. Launch via title takeover (not applet mode). After exit, read
   sdmc:/switch/sims2/sims2-status.txt. No log directory is verified yet; the SIMS2_SWITCH_*
   markers go through svcOutputDebugString, which needs an emulator or a debugger to read.
"""


def default_ini_text():
    """The app's own default ini (single source: switch/launcher/ini_parse.c) with data = zip."""
    source = INI_SOURCE.read_text(encoding="utf-8")
    literal = source.split("launcher_default_ini[] =")[1].split(";\n")[0]
    parts = STRING_LITERAL.findall(literal)
    text = "".join(bytes(part, "utf-8").decode("unicode_escape") for part in parts)
    if "data = folder" not in text:
        raise SystemExit("ERROR: launcher default ini no longer has 'data = folder'; update the kit")
    return text.replace("data = folder", "data = zip")


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nro", required=True, type=Path, help="Path to built .nro")
    parser.add_argument("--out", required=True, type=Path, help="Staging output directory")
    parser.add_argument("--game-zip", type=Path, default=None, help="Optional private game zip")
    parser.add_argument("--include-private", action="store_true",
                        help="Explicitly allow staging private game files")
    args = parser.parse_args(argv)

    if args.game_zip is not None and not args.include_private:
        print("ERROR: refusing to stage private --game-zip without --include-private", file=sys.stderr)
        return 2
    if not args.nro.is_file():
        print(f"ERROR: NRO not found: {args.nro}", file=sys.stderr)
        return 2

    base = args.out / "switch" / "sims2"
    (base / "game").mkdir(parents=True, exist_ok=True)
    (base / "userdata").mkdir(parents=True, exist_ok=True)

    shutil.copy2(args.nro, base / "sims2_m3.nro")
    (base / "sims2.ini").write_text(default_ini_text(), encoding="utf-8")
    (base / "README.txt").write_text(README_TEXT, encoding="utf-8")

    if args.game_zip is not None and args.include_private:
        print("WARNING: staging private game zip; DO NOT redistribute this staging tree", file=sys.stderr)
        shutil.copy2(args.game_zip, base / "game.zip")

    manifest_lines = []
    for item in sorted(base.rglob("*")):
        if item.is_file() and item.name != "MANIFEST.sha256":
            rel = item.relative_to(base).as_posix()
            manifest_lines.append(f"{sha256_file(item)}  {rel}")
    (base / "MANIFEST.sha256").write_text("\n".join(manifest_lines) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
