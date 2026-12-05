#!/usr/bin/env python3
"""Host unit tests for tools/check_hw_kit_ready.py (TDD)."""
from __future__ import annotations

import hashlib
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "check_hw_kit_ready.py"
TEST_SHA = "deadbeef"


def _write_valid_kit(tmp_path: Path, ini_body: str = "[debug]\nlog = true\ncm_probe = true\n") -> tuple[Path, Path]:
    kit = tmp_path / "kit"
    sims2 = kit / "switch" / "sims2"
    sims2.mkdir(parents=True)
    nro_bytes = b"NRO0_STUB\x00SIMS2_SWITCH_BUILD sha=%s\x00" + TEST_SHA.encode("ascii") + b"\x00"
    ref_nro = tmp_path / "ref_sims2_m3.nro"
    ref_nro.write_bytes(nro_bytes)
    (sims2 / "sims2_m3.nro").write_bytes(nro_bytes)
    (sims2 / "sims2.ini").write_text(ini_body, encoding="utf-8")
    manifest_lines = ["# game.zip excluded"]
    for name in ("sims2.ini", "sims2_m3.nro"):
        digest = hashlib.sha256((sims2 / name).read_bytes()).hexdigest()
        manifest_lines.append(f"{digest}  {name}")
    (sims2 / "MANIFEST.sha256").write_text("\n".join(manifest_lines) + "\n", encoding="utf-8")
    return kit, ref_nro


def _run_check(kit: Path, ref_nro: Path, sha: str = TEST_SHA) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--kit", str(kit), "--ref-nro", str(ref_nro), "--expected-sha", sha],
        capture_output=True, text=True,
    )


class CheckHwKitReadyTest(unittest.TestCase):
    def test_valid_kit_passes_all_items(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            kit, ref_nro = _write_valid_kit(Path(tmp))
            proc = _run_check(kit, ref_nro)
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            lines = [line for line in proc.stdout.splitlines() if line.strip()]
            self.assertEqual(len(lines), 4, proc.stdout)
            self.assertTrue(all("OK" in line for line in lines), proc.stdout)

    def test_tampered_nro_fails_sha256_and_manifest(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            kit, ref_nro = _write_valid_kit(Path(tmp))
            (kit / "switch" / "sims2" / "sims2_m3.nro").write_bytes(b"TAMPERED")
            proc = _run_check(kit, ref_nro)
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("NRO_SHA256: FALHA", proc.stdout)
            self.assertIn("MANIFEST: FALHA", proc.stdout)

    def test_tampered_manifest_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            kit, ref_nro = _write_valid_kit(Path(tmp))
            (kit / "switch" / "sims2" / "MANIFEST.sha256").write_text("0" * 64 + "  sims2.ini\n", encoding="utf-8")
            proc = _run_check(kit, ref_nro)
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("MANIFEST: FALHA", proc.stdout)

    def test_ini_missing_cm_probe_warns_and_missing_log_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            kit, ref_nro = _write_valid_kit(Path(tmp), "[debug]\nlog = true\ncm_probe = false\n")
            proc = _run_check(kit, ref_nro)
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            self.assertIn("SIMS2_INI: AVISO", proc.stdout)

            kit2, ref_nro2 = _write_valid_kit(Path(tmp) / "b", "[debug]\nlog = false\n")
            proc2 = _run_check(kit2, ref_nro2)
            self.assertNotEqual(proc2.returncode, 0)
            self.assertIn("SIMS2_INI: FALHA", proc2.stdout)

    def test_wrong_build_sha_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            kit, ref_nro = _write_valid_kit(Path(tmp))
            proc = _run_check(kit, ref_nro, sha="cafebabe")
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("BUILD_SHA: FALHA", proc.stdout)

    def test_doc_only_commit_ok_and_firmware_commit_fails_with_temp_git_repo(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            repo = tmp_path / "repo"
            (repo / "docs").mkdir(parents=True)
            (repo / "switch").mkdir(parents=True)
            subprocess.run(["git", "init", str(repo)], check=True, capture_output=True)
            subprocess.run(["git", "-C", str(repo), "config", "user.email", "t@t"], check=True, capture_output=True)
            subprocess.run(["git", "-C", str(repo), "config", "user.name", "t"], check=True, capture_output=True)
            (repo / "switch" / "a.c").write_text("int a = 1;\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(repo), "add", "."], check=True, capture_output=True)
            subprocess.run(["git", "-C", str(repo), "commit", "-m", "base"], check=True, capture_output=True)
            base_sha = subprocess.check_output(["git", "-C", str(repo), "rev-parse", "--short", "HEAD"], text=True).strip()

            kit = tmp_path / "kit"
            sims2 = kit / "switch" / "sims2"
            sims2.mkdir(parents=True)
            nro_bytes = b"NRO0\x00SIMS2_SWITCH_BUILD\x00" + base_sha.encode("ascii") + b"\x00"
            ref_nro = tmp_path / "ref.nro"
            ref_nro.write_bytes(nro_bytes)
            (sims2 / "sims2_m3.nro").write_bytes(nro_bytes)
            (sims2 / "sims2.ini").write_text("[debug]\nlog = true\ncm_probe = true\n", encoding="utf-8")
            manifest = [
                f"{hashlib.sha256((sims2 / 'sims2.ini').read_bytes()).hexdigest()}  sims2.ini",
                f"{hashlib.sha256(nro_bytes).hexdigest()}  sims2_m3.nro",
            ]
            (sims2 / "MANIFEST.sha256").write_text("\n".join(manifest) + "\n", encoding="utf-8")

            # Doc-only commit after build -> must still pass without --expected-sha
            (repo / "docs" / "note.md").write_text("doc\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(repo), "add", "."], check=True, capture_output=True)
            subprocess.run(["git", "-C", str(repo), "commit", "-m", "docs"], check=True, capture_output=True)
            proc_doc = subprocess.run(
                [sys.executable, str(SCRIPT), "--kit", str(kit), "--ref-nro", str(ref_nro), "--repo-root", str(repo)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc_doc.returncode, 0, proc_doc.stdout + proc_doc.stderr)
            self.assertIn("BUILD_SHA: OK", proc_doc.stdout)
            self.assertIn("KIT_DRIFT: 1 commit(s) desde", proc_doc.stdout)
            self.assertIn("entradas=nenhuma", proc_doc.stdout)

            # Firmware input commit after build -> must fail with 'NRO velho: rebuild'
            (repo / "switch" / "a.c").write_text("int a = 2;\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(repo), "add", "."], check=True, capture_output=True)
            subprocess.run(["git", "-C", str(repo), "commit", "-m", "fw"], check=True, capture_output=True)
            proc_fw = subprocess.run(
                [sys.executable, str(SCRIPT), "--kit", str(kit), "--ref-nro", str(ref_nro), "--repo-root", str(repo)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(proc_fw.returncode, 0)
            self.assertIn("NRO velho: rebuild", proc_fw.stdout)
            self.assertIn("KIT_DRIFT: 2 commit(s) desde", proc_fw.stdout)
            self.assertIn("switch/a.c", proc_fw.stdout)

    def test_default_checks_against_manifest_ignoring_shared_build_dir(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            kit, _ = _write_valid_kit(tmp_path)
            # Without --nro / --ref-nro, must validate against kit's own MANIFEST.sha256 (even if no build/ exists)
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--kit", str(kit), "--expected-sha", TEST_SHA],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            self.assertIn("NRO_SHA256: OK", proc.stdout)

            # With explicit --nro pointing to a different binary, must fail NRO_SHA256
            other_nro = tmp_path / "other.nro"
            other_nro.write_bytes(b"OTHER_BUILD")
            proc_bad = subprocess.run(
                [sys.executable, str(SCRIPT), "--kit", str(kit), "--nro", str(other_nro), "--expected-sha", TEST_SHA],
                capture_output=True, text=True,
            )
            self.assertNotEqual(proc_bad.returncode, 0)
            self.assertIn("NRO_SHA256: FALHA", proc_bad.stdout)


if __name__ == "__main__":
    unittest.main()
