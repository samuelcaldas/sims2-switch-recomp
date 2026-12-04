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

    def test_game_zip_goes_beside_the_ini_not_into_game_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            archive = tmp_path / "The-Sims-2-apkvision.zip"
            archive.write_bytes(b"PK")
            base = self.stage(tmp_path, "--game-zip", str(archive), "--include-private")
            self.assertTrue((base / "game.zip").is_file())
            self.assertFalse((base / "game" / archive.name).exists())

    def test_readme_names_the_index_location(self):
        with tempfile.TemporaryDirectory() as tmp:
            readme = (self.stage(Path(tmp)) / "README.txt").read_text()
        self.assertIn("game/game.zmi", readme)
        self.assertIn("sims2-status.txt", readme)


if __name__ == "__main__":
    unittest.main()
