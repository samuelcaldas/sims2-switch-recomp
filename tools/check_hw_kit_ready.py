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
FIRMWARE_INPUT_PATHS = ("switch", "android/host", "tools/build_switch_runtime.py", "generated")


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


def manifest_nro_sha256(sims2_dir: Path) -> str | None:
    """Return the SHA-256 recorded for sims2_m3.nro in MANIFEST.sha256, or None."""
    manifest = sims2_dir / "MANIFEST.sha256"
    if not manifest.is_file():
        return None
    for raw in manifest.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 1)
        if len(parts) == 2 and parts[1].strip() == "sims2_m3.nro":
            return parts[0]
    return None


def check_nro_sha256(sims2_dir: Path, ref_nro: Path | None = None) -> tuple[bool, str]:
    """Check staged sims2_m3.nro against explicit --nro, or against MANIFEST.sha256 by default."""
    kit_nro = sims2_dir / "sims2_m3.nro"
    if not kit_nro.is_file():
        return False, f"NRO_SHA256: FALHA (ausente: {kit_nro})"
    kit_sha = sha256_file(kit_nro)
    if ref_nro is not None:
        if not ref_nro.is_file():
            return False, f"NRO_SHA256: FALHA (referencia ausente: {ref_nro})"
        ref_sha = sha256_file(ref_nro)
        if kit_sha != ref_sha:
            return False, f"NRO_SHA256: FALHA (kit={kit_sha[:12]} != ref={ref_sha[:12]})"
        return True, f"NRO_SHA256: OK ({kit_sha[:12]})"
    manifest_sha = manifest_nro_sha256(sims2_dir)
    if manifest_sha is None:
        return False, "NRO_SHA256: FALHA (sims2_m3.nro ausente no MANIFEST.sha256)"
    if kit_sha != manifest_sha:
        return False, f"NRO_SHA256: FALHA (kit={kit_sha[:12]} != manifest={manifest_sha[:12]})"
    return True, f"NRO_SHA256: OK (manifest {kit_sha[:12]})"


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


def find_embedded_ancestor_sha(data: bytes, repo_root: Path) -> str | None:
    """Return the newest ancestor short SHA of HEAD embedded as NUL-terminated ASCII in `data`."""
    out = subprocess.check_output(["git", "-C", str(repo_root), "log", "--format=%h", "-n", "200", "HEAD"], text=True)
    for sha in out.splitlines():
        candidate = sha.strip()
        if candidate and f"{candidate}\x00".encode("ascii") in data:
            return candidate
    return None


def firmware_inputs_changed(sha: str, repo_root: Path) -> list[str]:
    """Return list of firmware input files changed between `sha` and HEAD."""
    out = subprocess.check_output(
        ["git", "-C", str(repo_root), "diff", "--name-only", sha, "HEAD", "--", *FIRMWARE_INPUT_PATHS],
        text=True,
    )
    return [line.strip() for line in out.splitlines() if line.strip()]


def format_kit_drift(sha: str | None, repo_root: Path) -> str:
    """Return an informational KIT_DRIFT line (never fails the check)."""
    if sha is None:
        return "KIT_DRIFT: desconhecido (SHA nao ancestral de HEAD)"
    count = subprocess.check_output(
        ["git", "-C", str(repo_root), "rev-list", "--count", f"{sha}..HEAD"], text=True
    ).strip()
    changed = firmware_inputs_changed(sha, repo_root)
    files_text = ", ".join(changed) if changed else "nenhuma"
    return f"KIT_DRIFT: {count} commit(s) desde {sha}; entradas={files_text}"


def check_build_sha(sims2_dir: Path, expected_sha: str | None = None, repo_root: Path = ROOT) -> tuple[bool, str]:
    """Check SIMS2_SWITCH_BUILD marker and embedded git SHA inside sims2_m3.nro."""
    kit_nro = sims2_dir / "sims2_m3.nro"
    if not kit_nro.is_file():
        return False, "BUILD_SHA: FALHA (NRO ausente)"
    data = kit_nro.read_bytes()
    if b"SIMS2_SWITCH_BUILD" not in data:
        return False, "BUILD_SHA: FALHA (SIMS2_SWITCH_BUILD ausente no NRO)"
    if expected_sha is not None:
        if f"{expected_sha}\x00".encode("ascii") not in data:
            return False, f"BUILD_SHA: FALHA (SHA esperado {expected_sha} nao encontrado no NRO)"
        return True, f"BUILD_SHA: OK ({expected_sha})"
    sha = find_embedded_ancestor_sha(data, repo_root)
    if sha is None:
        return False, "BUILD_SHA: FALHA (SHA do build nao encontrado como ancestral de HEAD)"
    if firmware_inputs_changed(sha, repo_root):
        return False, f"BUILD_SHA: FALHA (NRO velho: rebuild; entradas mudaram desde {sha})"
    return True, f"BUILD_SHA: OK ({sha}, entradas inalteradas)"


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kit", type=Path, default=DEFAULT_KIT, help="Staged kit directory")
    parser.add_argument("--nro", "--ref-nro", dest="ref_nro", type=Path, default=None,
                        help="Optional explicit NRO to compare against (do not rely on shared build/switch/m3)")
    parser.add_argument("--expected-sha", default=None, help="Expected short git SHA in NRO (default: ancestor check)")
    parser.add_argument("--repo-root", type=Path, default=ROOT, help="Git repository root for ancestor/diff checks")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    sims2_dir = resolve_sims2_dir(args.kit)
    checks = (
        check_nro_sha256(sims2_dir, args.ref_nro),
        check_manifest(sims2_dir),
        check_ini(sims2_dir),
        check_build_sha(sims2_dir, args.expected_sha, args.repo_root),
    )
    for _, line in checks:
        print(line)
    if args.expected_sha is None and (sims2_dir / "sims2_m3.nro").is_file():
        sha = find_embedded_ancestor_sha((sims2_dir / "sims2_m3.nro").read_bytes(), args.repo_root)
        print(format_kit_drift(sha, args.repo_root))
    return 0 if all(ok for ok, _ in checks) else 1


if __name__ == "__main__":
    raise SystemExit(main())
