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
1. Copy switch/sims2/ to the root of your exFAT SD card (sdmc:/switch/sims2/, including game/game.zmi).
2. Verify checksums on the SD card: (cd <sd>/switch/sims2 && sha256sum -c MANIFEST.sha256)
3. Ensure sims2.ini has [debug] log = true, launch sims2_m3.nro, and record your launch mode
   (Title Takeover vs Applet Mode).
4. Logs on SD: sdmc:/switch/sims2/sims2-log.txt (the newest lines), sims2-log.old.txt (the segment before it; the log rolls
   at 5 MiB), sims2-log.prev.txt + sims2-log.prev.old.txt (the previous run's pair), sims2-status.txt, sims2.log.
5. Collect logs after exit: python3 tools/collect_hw_logs.py --sd <mounted_sd_root>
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


class IniSettingError(ValueError):
    """A --ini-set argument the default ini cannot take."""


INI_ASSIGNMENT = re.compile(r"^([a-z_]+)\.([a-z_]+)=([A-Za-z0-9._-]+)$")


def apply_ini_settings(text, assignments):
    """Return the ini text with each SECTION.KEY=VALUE applied to a key the default ini already lists.

    Raises IniSettingError (main exits 2 before anything is staged) on a malformed assignment, a section or
    key the default ini does not have, or a value with anything but letters, digits, '.', '_' or '-'.
    """
    lines = text.split("\n")
    for assignment in assignments:
        match = INI_ASSIGNMENT.match(assignment)
        if not match:
            raise IniSettingError(f"ERROR: --ini-set {assignment!r}: expected SECTION.KEY=VALUE (letters, digits, . _ -)")
        section, key, value = match.groups()
        lines = set_ini_value(lines, section, key, value, assignment)
    return "\n".join(lines)


def set_ini_value(lines, section, key, value, assignment):
    current = None
    for index, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith("["):
            current = stripped.strip("[]")
        elif current == section and stripped.split("=")[0].strip() == key and "=" in stripped:
            lines[index] = f"{key} = {value}"
            return lines
    raise IniSettingError(f"ERROR: --ini-set {assignment!r}: the default ini has no [{section}] {key}")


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
    parser.add_argument("--nro", required=True, type=Path,
                        help="Explicit path to built .nro (build/switch/m3/ is shared and may be overwritten)")
    parser.add_argument("--out", required=True, type=Path, help="Staging output directory")
    parser.add_argument("--game-zip", type=Path, default=None, help="Optional private game zip")
    parser.add_argument("--include-private", action="store_true",
                        help="Explicitly allow staging private game files")
    parser.add_argument("--move-zip", action="store_true",
                        help="Move (rename on same filesystem) --game-zip instead of copying")
    parser.add_argument("--ini-set", action="append", default=[], metavar="SECTION.KEY=VALUE",
                        help="Set a key the default ini lists (repeatable), e.g. debug.audio=false")
    parser.add_argument("--expected-hashes", type=Path, default=None,
                        help="Optional JSON mapping relative paths to expected SHA-256 digests")
    args = parser.parse_args(argv)

    if args.game_zip is not None and not args.include_private:
        print("ERROR: refusing to stage private --game-zip without --include-private", file=sys.stderr)
        return 2
    if not args.nro.is_file():
        print(f"ERROR: NRO not found: {args.nro}", file=sys.stderr)
        return 2

    try:
        ini_text = apply_ini_settings(default_ini_text(), args.ini_set)
    except IniSettingError as error:
        print(error, file=sys.stderr)
        return 2
    base = args.out / "switch" / "sims2"
    (base / "game").mkdir(parents=True, exist_ok=True)
    (base / "userdata").mkdir(parents=True, exist_ok=True)

    shutil.copy2(args.nro, base / "sims2_m3.nro")
    atomic_write_text(base / "sims2.ini", ini_text)
    atomic_write_text(base / "README.txt", README_TEXT)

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
    atomic_write_text(base / "MANIFEST.sha256", "\n".join(manifest_lines) + "\n")
    print(f"rode: python3 tools/check_hw_kit_ready.py --kit {base}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
