"""Host tests for tools/package_switch_sdcard.py (TDD)."""
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SCRIPT = TOOLS / "package_switch_sdcard.py"


class PackageSwitchSdcardTest(unittest.TestCase):
    def test_stages_skeleton_ini_and_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "dummy.nro"
            nro.write_bytes(b"NRO0" + b"\x00" * 60)
            out = tmp_path / "stage"
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--nro", str(nro), "--out", str(out)],
                capture_output=True,
                text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            base = out / "switch" / "sims2"
            self.assertTrue((base / "sims2_m3.nro").is_file())
            self.assertTrue((base / "sims2.ini").is_file())
            self.assertTrue((base / "game").is_dir())
            self.assertTrue((base / "userdata").is_dir())
            self.assertTrue((base / "MANIFEST.sha256").is_file())
            self.assertTrue((base / "README.txt").is_file())
            self.assertIn(f"rode: python3 tools/check_hw_kit_ready.py --kit {base}", proc.stdout)

    def test_refuses_private_game_zip_without_flag(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "dummy.nro"
            nro.write_bytes(b"NRO0")
            gz = tmp_path / "game.zip"
            gz.write_bytes(b"PK")
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--nro", str(nro), "--out", str(tmp_path / "s"), "--game-zip", str(gz)],
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(proc.returncode, 0)

    def stage(self, tmp_path, *extra):
        nro = tmp_path / "dummy.nro"
        nro.write_bytes(b"NRO0")
        out = tmp_path / "stage"
        proc = subprocess.run([sys.executable, str(SCRIPT), "--nro", str(nro), "--out", str(out), *extra],
                              capture_output=True, text=True)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        return out / "switch" / "sims2"

    def test_staged_ini_is_the_real_default_with_zip_data(self):
        source = (TOOLS.parent / "switch" / "launcher" / "ini_parse.c").read_text()
        literal = source.split("launcher_default_ini[] =")[1].split(";\n")[0]
        real = "".join(bytes(part, "utf-8").decode("unicode_escape") for part in re.findall(r'"((?:[^"\\]|\\.)*)"', literal))
        with tempfile.TemporaryDirectory() as tmp:
            staged = (self.stage(Path(tmp)) / "sims2.ini").read_text()
        self.assertEqual(staged, real.replace("data = folder", "data = zip"))
        self.assertNotIn("[paths]", staged)

    def test_ini_set_changes_only_the_named_debug_keys(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "a").mkdir()
            (Path(tmp) / "b").mkdir()
            default = (self.stage(Path(tmp) / "a") / "sims2.ini").read_text()
            base = self.stage(Path(tmp) / "b", "--ini-set", "debug.audio=false", "--ini-set", "debug.frame_profile=true")
            staged = (base / "sims2.ini").read_text()
            manifest = (base / "MANIFEST.sha256").read_text()
        self.assertIn("audio = false\n", staged)
        self.assertIn("frame_profile = true\n", staged)
        self.assertEqual(staged.replace("audio = false", "audio = true").replace("frame_profile = true", "frame_profile = false"), default)
        self.assertIn("  sims2.ini\n", manifest)

    def test_ini_set_refuses_unknown_keys_sections_and_odd_values_before_staging(self):
        for argument in ("debug.nope=true", "nosuch.audio=false", "audio=false", "debug.audio=fal se", "debug.audio="):
            with tempfile.TemporaryDirectory() as tmp:
                nro = Path(tmp) / "dummy.nro"
                nro.write_bytes(b"NRO0")
                proc = subprocess.run([sys.executable, str(SCRIPT), "--nro", str(nro), "--out", str(Path(tmp) / "stage"),
                                       "--ini-set", argument], capture_output=True, text=True)
                self.assertEqual(proc.returncode, 2, argument)
                self.assertNotIn("unrecognized", proc.stderr)
                self.assertIn("--ini-set", proc.stderr, argument)
                self.assertFalse((Path(tmp) / "stage").exists(), argument)

    def test_game_zip_goes_beside_the_ini_not_into_game_dir(self):
        import hashlib, json
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            archive = tmp_path / "The-Sims-2-apkvision.zip"
            self._make_stored_zip(archive, b"E", b"D")
            hashes_file = tmp_path / "hashes.json"
            hashes_file.write_text(json.dumps({
                "EP9/TSBin/Sims2EP9.exe": hashlib.sha256(b"E").hexdigest(),
                "EP9/TSBin/ijl15.dll": hashlib.sha256(b"D").hexdigest(),
            }), encoding="utf-8")
            base = self.stage(
                tmp_path, "--game-zip", str(archive), "--include-private",
                "--expected-hashes", str(hashes_file),
            )
            self.assertTrue((base / "game.zip").is_file())
            self.assertFalse((base / "game" / archive.name).exists())

    def test_readme_names_the_index_location(self):
        with tempfile.TemporaryDirectory() as tmp:
            readme = (self.stage(Path(tmp)) / "README.txt").read_text()
        self.assertIn("game/game.zmi", readme)
        self.assertIn("sims2-status.txt", readme)

    def _make_stored_zip(self, path: Path, exe_bytes: bytes = b"EXE", dll_bytes: bytes = b"DLL"):
        import zipfile
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as zf:
            zf.writestr("EP9/TSBin/Sims2EP9.exe", exe_bytes)
            zf.writestr("EP9/TSBin/ijl15.dll", dll_bytes)
            zf.writestr("EP9/TSData/Res/extra.txt", b"ignored")

    def test_private_zip_builds_zmi_extracts_binaries_and_excludes_zip_from_manifest(self):
        import hashlib, json
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            archive = tmp_path / "game.zip"
            self._make_stored_zip(archive, b"EXE_DATA", b"DLL_DATA")
            hashes = {
                "EP9/TSBin/Sims2EP9.exe": hashlib.sha256(b"EXE_DATA").hexdigest(),
                "EP9/TSBin/ijl15.dll": hashlib.sha256(b"DLL_DATA").hexdigest(),
            }
            hashes_file = tmp_path / "hashes.json"
            hashes_file.write_text(json.dumps(hashes), encoding="utf-8")
            base = self.stage(
                tmp_path, "--game-zip", str(archive), "--include-private",
                "--expected-hashes", str(hashes_file),
            )
            self.assertTrue((base / "game" / "game.zmi").is_file())
            self.assertEqual((base / "game" / "EP9" / "TSBin" / "Sims2EP9.exe").read_bytes(), b"EXE_DATA")
            self.assertEqual((base / "game" / "EP9" / "TSBin" / "ijl15.dll").read_bytes(), b"DLL_DATA")
            self.assertFalse((base / "game" / "EP9" / "TSData").exists())
            manifest = (base / "MANIFEST.sha256").read_text(encoding="utf-8")
            self.assertIn("game.zip excluded", manifest)
            self.assertNotIn("  game.zip\n", manifest)

    def test_private_zip_hash_mismatch_fails_loudly(self):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "dummy.nro"
            nro.write_bytes(b"NRO0")
            archive = tmp_path / "game.zip"
            self._make_stored_zip(archive)
            hashes_file = tmp_path / "hashes.json"
            hashes_file.write_text(json.dumps({
                "EP9/TSBin/Sims2EP9.exe": "0" * 64,
                "EP9/TSBin/ijl15.dll": "0" * 64,
            }), encoding="utf-8")
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--nro", str(nro), "--out", str(tmp_path / "stage"),
                 "--game-zip", str(archive), "--include-private", "--expected-hashes", str(hashes_file)],
                capture_output=True, text=True,
            )
            self.assertNotEqual(proc.returncode, 0)
            self.assertIn("SHA-256 mismatch", proc.stderr)
            leftovers = list((tmp_path / "stage").rglob("Sims2EP9.exe"))
            self.assertEqual(leftovers, [], "a binary that failed verification was left on the staged card")
            self.assertTrue(archive.exists(), "the source zip must not be moved when verification fails")

    def test_move_zip_removes_source_on_same_filesystem(self):
        import hashlib, json
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            archive = tmp_path / "game.zip"
            self._make_stored_zip(archive, b"E", b"D")
            hashes_file = tmp_path / "hashes.json"
            hashes_file.write_text(json.dumps({
                "EP9/TSBin/Sims2EP9.exe": hashlib.sha256(b"E").hexdigest(),
                "EP9/TSBin/ijl15.dll": hashlib.sha256(b"D").hexdigest(),
            }), encoding="utf-8")
            base = self.stage(
                tmp_path, "--game-zip", str(archive), "--include-private",
                "--move-zip", "--expected-hashes", str(hashes_file),
            )
            self.assertTrue((base / "game.zip").is_file())
            self.assertFalse(archive.exists())


class AtomicWriteTest(unittest.TestCase):
    def test_atomic_write_preserves_dest_on_failure(self):
        import os
        from unittest.mock import patch
        sys.path.insert(0, str(TOOLS))
        import package_switch_sdcard as pss
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "MANIFEST.sha256"
            dest.write_text("ORIGINAL\n", encoding="utf-8")
            with patch.object(os, "replace", side_effect=OSError("disk full")):
                with self.assertRaises(OSError):
                    pss.atomic_write_text(dest, "PARTIAL\n")
            self.assertEqual(dest.read_text(encoding="utf-8"), "ORIGINAL\n")


class KitReadmeChecklistTest(unittest.TestCase):
    def test_readme_includes_sha_check_and_collect_hw_logs(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "dummy.nro"
            nro.write_bytes(b"NRO0")
            out = tmp_path / "stage"
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--nro", str(nro), "--out", str(out)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            readme = (out / "switch" / "sims2" / "README.txt").read_text(encoding="utf-8")
            self.assertIn("sha256sum -c MANIFEST.sha256", readme)
            self.assertIn("collect_hw_logs.py", readme)


if __name__ == "__main__":
    unittest.main()
