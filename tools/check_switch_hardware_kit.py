"""Host tests for tools/package_switch_sdcard.py (TDD)."""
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
            self.assertTrue((base / "logs").is_dir())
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


if __name__ == "__main__":
    unittest.main()
