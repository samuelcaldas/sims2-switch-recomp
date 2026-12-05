"""Host test: run_switch_emulator.run rejects missing/directory --nro before calling docker."""
import os
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import run_switch_emulator  # noqa: E402


class NroGuardTest(unittest.TestCase):
    def test_missing_and_dir_nro_fail_before_docker(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            fake_bin = tmp_path / "bin"
            fake_bin.mkdir()
            docker_sh = fake_bin / "docker"
            docker_sh.write_text("#!/bin/sh\necho DOCKER_CALLED >&2\nexit 99\n", encoding="utf-8")
            docker_sh.chmod(0o755)
            old_path = os.environ.get("PATH", "")
            os.environ["PATH"] = f"{fake_bin}:{old_path}"
            try:
                missing = tmp_path / "missing.nro"
                with self.assertRaises(ValueError) as ctx1:
                    run_switch_emulator.run("docker-dev", "img", missing, tmp_path, 5)
                self.assertIn(str(missing), str(ctx1.exception))
                self.assertFalse(missing.exists())

                nro_dir = tmp_path / "dir.nro"
                nro_dir.mkdir()
                with self.assertRaises(ValueError) as ctx2:
                    run_switch_emulator.run("docker-dev", "img", nro_dir, tmp_path, 5)
                self.assertIn(str(nro_dir), str(ctx2.exception))
            finally:
                os.environ["PATH"] = old_path


if __name__ == "__main__":
    unittest.main()
