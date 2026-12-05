"""Host test: mounted rw sdcard_dir, --user, non-ignored refusal, --fresh-sdcard, and host dump."""
import os
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import run_switch_emulator  # noqa: E402


class EmulatorSdmcVolumeTest(unittest.TestCase):
    def test_mounts_rw_volume_as_non_root_and_dumps_from_host(self):
        with tempfile.TemporaryDirectory(dir=REPO / "build") as tmp:
            tmp_path = Path(tmp)
            fake_bin = tmp_path / "bin"
            fake_bin.mkdir()
            calls_log = tmp_path / "calls.txt"
            docker_sh = fake_bin / "docker"
            docker_sh.write_text(
                f'#!/bin/sh\necho "$*" >> "{calls_log}"\n'
                'case "$*" in *run*) echo "SIMS2_SWITCH_BOOT_OK" ;; esac\nexit 0\n',
                encoding="utf-8",
            )
            docker_sh.chmod(0o755)
            nro = tmp_path / "app.nro"
            nro.write_bytes(b"NRO0")
            sdcard = tmp_path / "sdcard"
            (sdcard / "switch" / "sims2").mkdir(parents=True)
            (sdcard / "switch" / "sims2" / "stale.txt").write_text("old", encoding="utf-8")

            old_path = os.environ.get("PATH", "")
            os.environ["PATH"] = f"{fake_bin}:{old_path}"
            try:
                code = run_switch_emulator.run(
                    "docker-dev", "img", nro, tmp_path, 5,
                    sdcard_dir=sdcard, fresh_sdcard=True,
                )
                self.assertEqual(code, 0)
            finally:
                os.environ["PATH"] = old_path

            self.assertFalse((sdcard / "switch" / "sims2" / "stale.txt").exists())
            calls = calls_log.read_text(encoding="utf-8")
            self.assertIn(":/tmp/ryu/sdcard:rw", calls)
            self.assertIn(f"--user {os.getuid()}:{os.getgid()}", calls)

    def test_refuses_non_ignored_sdcard_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            nro = tmp_path / "app.nro"
            nro.write_bytes(b"NRO0")
            with self.assertRaises(ValueError):
                run_switch_emulator.run(
                    "docker-dev", "img", nro, tmp_path, 5,
                    sdcard_dir=REPO / "docs",
                )


if __name__ == "__main__":
    unittest.main()
