#!/usr/bin/env python3
"""Verify a staged Switch hardware-gate kit directory is ready for console testing."""
from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_KIT = ROOT / "build" / "switch-hw-kit"
DEFAULT_REF_NRO = ROOT / "build" / "switch" / "m3" / "sims2_m3.nro"


def sha256_file(path: Path) -> str:
    """Return lowercase hex SHA-256 of `path`."""
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def resolve_sims2_dir(kit: Path) -> Path:
    """Accept either the staging root or its switch/sims2 subdirectory."""
    nested = kit / "switch" / "sims2"
    return nested if nested.is_dir() else kit


def check_nro_sha256(sims2_dir: Path, ref_nro: Path) -> tuple[bool, str]:
    """Check that staged sims2_m3.nro matches reference NRO SHA-256."""
    kit_nro = sims2_dir / "sims2_m3.nro"
    if not kit_nro.is_file():
        return False, f"NRO_SHA256: FALHA (ausente: {kit_nro})"
    if not ref_nro.is_file():
        return False, f"NRO_SHA256: FALHA (referencia ausente: {ref_nro})"
    kit_sha = sha256_file(kit_nro)
    ref_sha = sha256_file(ref_nro)
    if kit_sha != ref_sha:
        return False, f"NRO_SHA256: FALHA (kit={kit_sha[:12]} != ref={ref_sha[:12]})"
    return True, f"NRO_SHA256: OK ({kit_sha[:12]})"


def check_manifest(sims2_dir: Path) -> tuple[bool, str]:
    """Verify every file listed in MANIFEST.sha256."""
    manifest = sims2_dir / "MANIFEST.sha256"
    if not manifest.is_file():
        return False, f"MANIFEST: FALHA (ausente: {manifest})"
    checked = 0
    for raw in manifest.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 1)
        if len(parts) != 2:
            return False, f"MANIFEST: FALHA (linha invalida: {line})"
        expected, rel_path = parts[0], parts[1].strip()
        target = sims2_dir / rel_path
        if not target.is_file() or sha256_file(target) != expected:
            return False, f"MANIFEST: FALHA ({rel_path})"
        checked += 1
    if checked == 0:
        return False, "MANIFEST: FALHA (vazio)"
    return True, f"MANIFEST: OK ({checked} arquivos)"


def parse_debug_section(ini_path: Path) -> dict[str, str]:
    """Return key -> value map for keys under [debug] in `ini_path`."""
    values: dict[str, str] = {}
    in_debug = False
    for raw in ini_path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.split(";", 1)[0].strip()
        if not line:
            continue
        if line.startswith("["):
            in_debug = line == "[debug]"
            continue
        if in_debug and "=" in line:
            key, val = line.split("=", 1)
            values[key.strip()] = val.strip().lower()
    return values


def check_ini(sims2_dir: Path) -> tuple[bool, str]:
    """Check [debug] log = true (required) and cm_probe = true (warn if absent)."""
    ini_path = sims2_dir / "sims2.ini"
    if not ini_path.is_file():
        return False, f"SIMS2_INI: FALHA (ausente: {ini_path})"
    debug = parse_debug_section(ini_path)
    if debug.get("log") != "true":
        return False, f"SIMS2_INI: FALHA ([debug] log={debug.get('log', 'ausente')})"
    if debug.get("cm_probe") != "true":
        return True, f"SIMS2_INI: AVISO ([debug] log=true, cm_probe={debug.get('cm_probe', 'ausente')})"
    return True, "SIMS2_INI: OK ([debug] log=true, cm_probe=true)"


def git_head_short() -> str:
    """Return short HEAD SHA of ROOT."""
    return subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"], text=True).strip()


def check_build_sha(sims2_dir: Path, expected_sha: str) -> tuple[bool, str]:
    """Check SIMS2_SWITCH_BUILD marker and expected short git SHA inside sims2_m3.nro."""
    kit_nro = sims2_dir / "sims2_m3.nro"
    if not kit_nro.is_file():
        return False, "BUILD_SHA: FALHA (NRO ausente)"
    data = kit_nro.read_bytes()
    if b"SIMS2_SWITCH_BUILD" not in data:
        return False, "BUILD_SHA: FALHA (SIMS2_SWITCH_BUILD ausente no NRO)"
    if f"{expected_sha}\x00".encode("ascii") not in data:
        return False, f"BUILD_SHA: FALHA (SHA esperado {expected_sha} nao encontrado no NRO)"
    return True, f"BUILD_SHA: OK ({expected_sha})"


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kit", type=Path, default=DEFAULT_KIT, help="Staged kit directory")
    parser.add_argument("--ref-nro", type=Path, default=DEFAULT_REF_NRO, help="Reference NRO path")
    parser.add_argument("--expected-sha", default=None, help="Expected short git SHA in NRO (default: HEAD)")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    sims2_dir = resolve_sims2_dir(args.kit)
    expected_sha = args.expected_sha or git_head_short()
    checks = (
        check_nro_sha256(sims2_dir, args.ref_nro),
        check_manifest(sims2_dir),
        check_ini(sims2_dir),
        check_build_sha(sims2_dir, expected_sha),
    )
    for _, line in checks:
        print(line)
    return 0 if all(ok for ok, _ in checks) else 1


if __name__ == "__main__":
    raise SystemExit(main())
