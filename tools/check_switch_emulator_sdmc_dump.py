"""Host test: mounted rw sdcard_dir, --user, non-ignored refusal, --fresh-sdcard, and host dump."""
import io
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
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
            self.assertIn(":/sdcard-host:rw", calls)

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

    def test_reused_sdcard_clears_stale_logs_and_uses_sfn_for_game_zip(self):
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
            fake_zip = tmp_path / "game.zip"
            fake_zip.write_bytes(b"PK")
            sdcard = tmp_path / "sdcard"
            sims2 = sdcard / "switch" / "sims2"
            sims2.mkdir(parents=True)
            (sims2 / "sims2-log.txt").write_text("OLD_RUN_MARKER\n", encoding="utf-8")
            (sims2 / "sims2-log.prev.txt").write_text("OLD_PREV\n", encoding="utf-8")
            (sims2 / "sims2-log.old.txt").write_text("OLD_OLDER_SEGMENT\n", encoding="utf-8")
            (sims2 / "sims2-log.prev.old.txt").write_text("OLD_PREV_OLDER_SEGMENT\n", encoding="utf-8")
            (sims2 / "game.zip").symlink_to("/nonexistent/old.zip")

            old_path = os.environ.get("PATH", "")
            os.environ["PATH"] = f"{fake_bin}:{old_path}"
            buf = io.StringIO()
            try:
                with redirect_stdout(buf):
                    code = run_switch_emulator.run(
                        "docker-dev", "img", nro, tmp_path, 5,
                        sdcard_dir=sdcard, archive=fake_zip, fresh_sdcard=False,
                    )
                self.assertEqual(code, 0)
            finally:
                os.environ["PATH"] = old_path

            out = buf.getvalue()
            self.assertNotIn("OLD_RUN_MARKER", out)
            self.assertNotIn("OLD_PREV", out)
            self.assertFalse((sims2 / "sims2-log.old.txt").exists(), "a rolled segment of an earlier run was kept")
            self.assertFalse((sims2 / "sims2-log.prev.old.txt").exists(), "a rolled segment of an earlier run was kept")
            calls = calls_log.read_text(encoding="utf-8")
            self.assertIn("ln -sfn /sdmc-zip/game.zip", calls)

    def test_host_dump_prints_the_rolled_segment_before_the_current_one(self):
        with tempfile.TemporaryDirectory() as tmp:
            sims2 = Path(tmp) / "switch" / "sims2"
            sims2.mkdir(parents=True)
            (sims2 / "sims2-log.txt").write_text("CURRENT_SEGMENT_LINE\n", encoding="utf-8")
            (sims2 / "sims2-log.old.txt").write_text("OLDER_SEGMENT_LINE\n", encoding="utf-8")
            buf = io.StringIO()
            with redirect_stdout(buf):
                run_switch_emulator.dump_sdmc_from_host(tmp)
            out = buf.getvalue()
            self.assertIn("=== SDMC sims2-log.old.txt BEGIN ===", out)
            self.assertLess(out.index("OLDER_SEGMENT_LINE"), out.index("CURRENT_SEGMENT_LINE"))

    def test_docker_dump_script_lists_the_rolled_segments(self):
        self.assertIn("sims2-log.old.txt", run_switch_emulator.SCRIPT_SDMC_DUMP)
        self.assertIn("sims2-log.prev.old.txt", run_switch_emulator.SCRIPT_SDMC_DUMP)


if __name__ == "__main__":
    unittest.main()
