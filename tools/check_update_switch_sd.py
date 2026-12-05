#!/usr/bin/env python3
"""Checks tools/update_switch_sd.ps1 against fake ssh/scp shims (no network, no real SD card)."""
from __future__ import annotations

import hashlib
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "update_switch_sd.ps1"
SSH_SHIM = '#!/bin/bash\nwhile [[ "$1" == -* ]]; do if [[ "$1" == -o ]]; then shift 2; else shift; fi; done\nshift\nexec bash -c "$*"\n'
SCP_SHIM = '#!/bin/bash\nwhile [[ "$1" == -* ]]; do if [[ "$1" == -o ]]; then shift 2; else shift; fi; done\ncp "${1#*:}" "$2"\n'


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class UpdateScriptCase(unittest.TestCase):
    def setUp(self):
        self.base = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.base, True)
        self.bin = self.base / "bin"
        self.remote = self.base / "remote"
        self.local = self.base / "local"
        for folder in (self.bin, self.remote, self.local / "game", self.local / "userdata"):
            folder.mkdir(parents=True)
        for name, text in (("ssh", SSH_SHIM), ("scp", SCP_SHIM)):
            (self.bin / name).write_text(text)
            (self.bin / name).chmod(0o755)
        self.publish(b"NRO-NEW", b"README-NEW")
        (self.local / "sims2_m3.nro").write_bytes(b"NRO-OLD")
        (self.local / "sims2.ini").write_text("[game]\nedition = EP9\n[debug]\nlog = true\ncm_probe = false\nmy_setting = keep\n")
        (self.local / "game" / "sentinel.bin").write_bytes(b"private")
        (self.local / "userdata" / "save.dat").write_bytes(b"save")

    def publish(self, nro: bytes, readme: bytes):
        (self.remote / "sims2_m3.nro").write_bytes(nro)
        (self.remote / "README.txt").write_bytes(readme)
        (self.remote / "sims2.ini").write_text("[debug]\nlog = true\ncm_probe = false\n")
        manifest = "".join(f"{sha256((self.remote / n).read_bytes())}  {n}\n" for n in ("sims2_m3.nro", "README.txt", "sims2.ini"))
        (self.remote / "MANIFEST.sha256").write_text(manifest)

    def run_script(self, *extra):
        env = dict(os.environ, PATH=f"{self.bin}{os.pathsep}{os.environ['PATH']}")
        command = ["pwsh", "-NoProfile", "-File", str(SCRIPT), "-RemoteHost", "fake", "-RemoteKit", str(self.remote),
                   "-LocalDir", str(self.local), *extra]
        return subprocess.run(command, env=env, capture_output=True, text=True, timeout=60)

    def test_updates_binary_keeps_ini_and_private_data(self):
        result = self.run_script()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual((self.local / "sims2_m3.nro").read_bytes(), b"NRO-NEW")
        self.assertIn("my_setting = keep", (self.local / "sims2.ini").read_text())
        self.assertEqual((self.local / "game" / "sentinel.bin").read_bytes(), b"private")
        self.assertEqual((self.local / "userdata" / "save.dat").read_bytes(), b"save")
        self.assertIn(sha256(b"NRO-NEW")[:12], result.stdout)

    def test_second_run_copies_nothing(self):
        self.run_script()
        result = self.run_script()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("up to date", result.stdout)

    def test_corrupted_transfer_keeps_old_binary(self):
        (self.remote / "sims2_m3.nro").write_bytes(b"NRO-TAMPERED")
        result = self.run_script()
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual((self.local / "sims2_m3.nro").read_bytes(), b"NRO-OLD")
        self.assertEqual([p.name for p in self.local.glob("*.new")], [])

    def test_phase_probe_and_game_toggle_cm_probe_only(self):
        self.assertEqual(self.run_script("-Phase", "probe").returncode, 0)
        probe_ini = (self.local / "sims2.ini").read_text()
        self.assertIn("cm_probe = true", probe_ini)
        self.assertIn("my_setting = keep", probe_ini)
        self.assertEqual(self.run_script("-Phase", "game").returncode, 0)
        self.assertIn("cm_probe = false", (self.local / "sims2.ini").read_text())

    def test_phase_adds_missing_key(self):
        (self.local / "sims2.ini").write_text("[game]\nedition = EP9\n[debug]\nlog = true\n")
        self.assertEqual(self.run_script("-Phase", "probe").returncode, 0)
        self.assertIn("cm_probe = true", (self.local / "sims2.ini").read_text())

    def test_missing_local_folder_fails_before_any_remote_call(self):
        shutil.rmtree(self.local)
        result = self.run_script()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Local folder not found", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
