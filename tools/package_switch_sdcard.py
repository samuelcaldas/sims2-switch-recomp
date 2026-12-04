"""Stage a Nintendo Switch SD card skeleton for the hardware gate (never touches real SD)."""
import argparse
import hashlib
import shutil
import sys
from pathlib import Path

DEFAULT_INI = """\
; The Sims 2 Switch Hardware Gate Configuration (sdmc:/switch/sims2/sims2.ini)
; Edit paths/options below before launching via title takeover.
[paths]
game_zip = sdmc:/switch/sims2/game/The-Sims-2-apkvision.zip
game_index = sdmc:/switch/sims2/game/game.zmi
userdata = sdmc:/switch/sims2/userdata
logs = sdmc:/switch/sims2/logs

[display]
width = 1280
height = 720
"""

README_TEXT = """\
The Sims 2 Switch Hardware Gate Staging Kit
==========================================
1. Copy the contents of this staging folder to the root of your exFAT SD card
   (so sdmc:/switch/sims2/sims2_m3.nro is present).
2. Place your own game data zip at sdmc:/switch/sims2/game/ and generate/copy
   game.zmi if required.
3. Launch via title takeover (hold R while launching a game, NOT applet mode).
4. Inspect sdmc:/switch/sims2/logs/ and sims2-status.txt after exit.
"""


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
    (base / "logs").mkdir(parents=True, exist_ok=True)
    (base / "userdata").mkdir(parents=True, exist_ok=True)

    shutil.copy2(args.nro, base / "sims2_m3.nro")
    (base / "sims2.ini").write_text(DEFAULT_INI, encoding="utf-8")
    (base / "README.txt").write_text(README_TEXT, encoding="utf-8")

    if args.game_zip is not None and args.include_private:
        print("WARNING: staging private game zip; DO NOT redistribute this staging tree", file=sys.stderr)
        shutil.copy2(args.game_zip, base / "game" / args.game_zip.name)

    manifest_lines = []
    for item in sorted(base.rglob("*")):
        if item.is_file() and item.name != "MANIFEST.sha256":
            rel = item.relative_to(base).as_posix()
            manifest_lines.append(f"{sha256_file(item)}  {rel}")
    (base / "MANIFEST.sha256").write_text("\n".join(manifest_lines) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
