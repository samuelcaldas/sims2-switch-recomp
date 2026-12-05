"""Stage a Nintendo Switch SD card skeleton for the hardware gate (never touches real SD)."""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INI_SOURCE = ROOT / "switch" / "launcher" / "ini_parse.c"
FILES_CHECK_SOURCE = ROOT / "switch" / "launcher" / "files_check.c"
ZIP_INDEX_TOOL = ROOT / "tools" / "build_switch_zip_index.py"
STRING_LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
LEGACY_PAIR = re.compile(r'\{\s*"(EP9/TSBin/[^"]+)"\s*,\s*"([0-9a-f]{64})"')

README_TEXT = """\
The Sims 2 Switch Hardware Gate Staging Kit (spike, not playable)
================================================================
1. Copy the switch/sims2 folder of this staging tree to the root of your exFAT SD
   card, so sdmc:/switch/sims2/sims2_m3.nro exists.
2. Layout under sdmc:/switch/sims2/:
   - sims2_m3.nro
   - sims2.ini (already has data = zip; edit only if you know why)
   - game.zip (stored game ZIP)
   - game/game.zmi (built via python3 -I tools/build_switch_zip_index.py)
   - game/EP9/TSBin/Sims2EP9.exe and game/EP9/TSBin/ijl15.dll
3. Launch via title takeover (not applet mode). After exit, read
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


def load_expected_hashes(override_path):
    """Load expected SHA-256 hashes from override JSON or switch/launcher/files_check.c."""
    if override_path is not None:
        return json.loads(override_path.read_text(encoding="utf-8"))
    source = FILES_CHECK_SOURCE.read_text(encoding="utf-8")
    return dict(LEGACY_PAIR.findall(source))


def atomic_write_text(path, content):
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(content, encoding="utf-8")
    os.replace(tmp, path)


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def extract_and_verify_binaries(archive_path, game_dir, expected_hashes):
    """Extract only legacy_requirements binaries from archive_path and verify SHA-256."""
    with zipfile.ZipFile(archive_path, "r") as zf:
        for rel_path, expected_sha in expected_hashes.items():
            dest = game_dir / rel_path
            dest.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(rel_path, "r") as src, open(dest, "wb") as dst:
                shutil.copyfileobj(src, dst)
            actual = sha256_file(dest)
            if actual != expected_sha:
                dest.unlink()  # never leave a file that failed verification on the staged card
                raise SystemExit(f"ERROR: SHA-256 mismatch for {rel_path}: expected {expected_sha}, got {actual}")


def stage_game_zip(src, dst, move_zip):
    """Copy or move (rename on same filesystem) src to dst."""
    if not move_zip:
        shutil.copy2(src, dst)
        return
    try:
        os.replace(src, dst)
    except OSError:
        shutil.copy2(src, dst)
        src.unlink()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nro", required=True, type=Path, help="Path to built .nro")
    parser.add_argument("--out", required=True, type=Path, help="Staging output directory")
    parser.add_argument("--game-zip", type=Path, default=None, help="Optional private game zip")
    parser.add_argument("--include-private", action="store_true",
                        help="Explicitly allow staging private game files")
    parser.add_argument("--move-zip", action="store_true",
                        help="Move (rename on same filesystem) --game-zip instead of copying")
    parser.add_argument("--expected-hashes", type=Path, default=None,
                        help="Optional JSON mapping relative paths to expected SHA-256 digests")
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
        expected = load_expected_hashes(args.expected_hashes)
        subprocess.run(
            [sys.executable, "-I", str(ZIP_INDEX_TOOL),
             "--zip", str(args.game_zip), "--out", str(base / "game" / "game.zmi")],
            check=True,
        )
        extract_and_verify_binaries(args.game_zip, base / "game", expected)
        stage_game_zip(args.game_zip, base / "game.zip", args.move_zip)

    manifest_lines = ["# game.zip excluded (private archive)"]
    for item in sorted(base.rglob("*")):
        if item.is_file() and item.name not in ("MANIFEST.sha256", "game.zip"):
            rel = item.relative_to(base).as_posix()
            manifest_lines.append(f"{sha256_file(item)}  {rel}")
    (base / "MANIFEST.sha256").write_text("\n".join(manifest_lines) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
