"""Read the launcher's small INI and validate ZIP presence without reading game data."""
import os
from pathlib import Path

INI_LIMIT = 16 * 1024
LINE_LIMIT = 256


class ZipMissingError(ValueError):
    """A requested game archive cannot be used."""


def effective_ini(sdmc, sdcard_dir=None, fresh_sdcard=False):
    if sdmc is None:
        return None
    source = Path(sdmc) / "sims2.ini"
    if source.is_symlink():
        raise ValueError("sims2.ini must be a regular, non-symlink file")
    if source.exists():
        return source
    if sdcard_dir is not None and not fresh_sdcard:
        return Path(sdcard_dir) / "switch" / "sims2" / "sims2.ini"
    return None


def zip_required(sdmc, sdcard_dir=None, fresh_sdcard=False):
    path = effective_ini(sdmc, sdcard_dir, fresh_sdcard)
    if path is None or not path.exists():
        return False
    if path.is_symlink() or not path.is_file():
        raise ValueError("sims2.ini must be a regular, non-symlink file")
    with path.open("rb") as source:
        data = source.read(INI_LIMIT + 1)
    if len(data) > INI_LIMIT or any((byte < 32 and byte not in (9, 10, 13)) or byte == 127 for byte in data):
        return False  # launcher resets invalid whole files to defaults
    try:
        text = data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return False
    section, mode, tone, probe = "", "folder", False, False
    for line in text.split("\n"):
        line = line.removesuffix("\r")
        if len(line.encode("utf-8")) > LINE_LIMIT:
            continue
        line = line.split(";", 1)[0].strip(" \t\r")
        if line.startswith("["):
            section = line
            continue
        if "=" not in line:
            continue
        key, value = (part.strip(" \t\r") for part in line.split("=", 1))
        if section == "[game]" and key == "data" and value in ("zip", "folder"):
            mode = value
        elif section == "[debug]" and key in ("tone", "cm_probe") and value in ("true", "false", "1", "0"):
            flag = value in ("true", "1")
            if key == "tone": tone = flag
            else: probe = flag
    return mode == "zip" and not (tone or probe)


def validate_game_zip(sdmc, archive, required=False, sdcard_dir=None, fresh_sdcard=False):
    needed = required or zip_required(sdmc, sdcard_dir, fresh_sdcard)
    if archive is None:
        if needed:
            raise ZipMissingError("ZIP do jogo ausente: monte o arquivo e informe --zip (ou alias zip na fila)")
        return
    archive = Path(archive)
    if archive.is_symlink() or not archive.is_file() or not os.access(archive, os.R_OK):
        raise ZipMissingError("ZIP do jogo ausente ou ilegível: verifique a montagem e o alias zip")
