#!/usr/bin/env python3
"""Verify that the SD card layout staged by package_switch_sdcard.py passes real launcher_prepare."""
from __future__ import annotations

import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PACKAGER = ROOT / "tools" / "package_switch_sdcard.py"
SOURCES = ("ini_parse", "ini_values", "mode_profile", "gfx_options", "gfx_presets", "gfx_ini", "status_report",
           "edition_files", "preflight")

HARNESS_C = r"""
#include <stdio.h>
#include "file_system_posix.h"
#include "preflight.h"

int main(int argc, char **argv) {
    if (argc != 5) return 2;
    struct file_system_posix posix;
    if (!file_system_posix_init(&posix, argv[1])) return 2;
    struct file_system files = file_system_posix_table(&posix);
    struct launcher_preflight result;
    bool ready = launcher_prepare(&files, argv[2], argv[3], argv[4], &result);
    printf("ready=%d unsupported_edition=%d\n", ready ? 1 : 0, result.unsupported_edition ? 1 : 0);
    return ready ? 0 : 1;
}
"""


def make_stored_zip(path: Path, exe_bytes: bytes, dll_bytes: bytes) -> None:
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as zf:
        zf.writestr("EP9/TSBin/Sims2EP9.exe", exe_bytes)
        zf.writestr("EP9/TSBin/ijl15.dll", dll_bytes)


def build_harness(tmp_path: Path, exe_sha: str, dll_sha: str) -> Path:
    files_check_src = (ROOT / "switch" / "launcher" / "files_check.c").read_text(encoding="utf-8")
    patched_fc = (
        files_check_src
        .replace("7b65c2e8cb3100368d3e10db422768d99ef07169a7cee3aa30e6908aefd0ea88", exe_sha)
        .replace("41d37bfb0a39017497e0aa373dc01f71ac9c5046c75f7cd269bee52112a5f3a1", dll_sha)
    )
    fc_c = tmp_path / "files_check.c"
    fc_c.write_text(patched_fc, encoding="utf-8")
    harness_c = tmp_path / "harness.c"
    harness_c.write_text(HARNESS_C, encoding="utf-8")
    binary = tmp_path / "launcher_probe"
    subprocess.run(
        [
            "cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-Iswitch/launcher", "-Iswitch/app", "-Iswitch/host", "-Iandroid/launcher/native",
            str(harness_c), str(fc_c),
            *(f"switch/launcher/{name}.c" for name in SOURCES),
            "switch/host/sha256.c", "switch/host/file_system_posix.c", "android/launcher/native/zipmount.c",
            "-o", str(binary),
        ],
        cwd=ROOT,
        check=True,
    )
    return binary


class KitVsLauncherTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp_path = Path(self._tmp.name)
        self.exe_bytes = b"SYNTHETIC_SIMS2_EXE"
        self.dll_bytes = b"SYNTHETIC_IJL15_DLL"
        self.exe_sha = hashlib.sha256(self.exe_bytes).hexdigest()
        self.dll_sha = hashlib.sha256(self.dll_bytes).hexdigest()
        self.binary = build_harness(self.tmp_path, self.exe_sha, self.dll_sha)

        nro = self.tmp_path / "dummy.nro"
        nro.write_bytes(b"NRO0")
        archive = self.tmp_path / "source.zip"
        make_stored_zip(archive, self.exe_bytes, self.dll_bytes)
        hashes_file = self.tmp_path / "hashes.json"
        hashes_file.write_text(json.dumps({
            "EP9/TSBin/Sims2EP9.exe": self.exe_sha,
            "EP9/TSBin/ijl15.dll": self.dll_sha,
        }), encoding="utf-8")
        out = self.tmp_path / "stage"
        subprocess.run(
            [sys.executable, str(PACKAGER), "--nro", str(nro), "--out", str(out),
             "--game-zip", str(archive), "--include-private", "--expected-hashes", str(hashes_file)],
            check=True, capture_output=True, text=True,
        )
        self.base = out / "switch" / "sims2"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def run_launcher(self) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [str(self.binary), str(self.base), str(self.base / "game"),
             str(self.base / "game.zip"), str(self.base / "game" / "game.zmi")],
            capture_output=True, text=True,
        )

    def test_staged_kit_passes_real_launcher_prepare(self) -> None:
        proc = self.run_launcher()
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("ready=1", proc.stdout)

    def test_missing_zmi_fails(self) -> None:
        (self.base / "game" / "game.zmi").unlink()
        self.assertNotEqual(self.run_launcher().returncode, 0)

    def test_exe_outside_ep9_tsbin_fails(self) -> None:
        ini = self.base / "sims2.ini"
        ini.write_text(ini.read_text(encoding="utf-8").replace("data = zip", "data = folder"), encoding="utf-8")
        exe = self.base / "game" / "EP9" / "TSBin" / "Sims2EP9.exe"
        exe.rename(self.base / "game" / "Sims2EP9.exe")
        self.assertNotEqual(self.run_launcher().returncode, 0)

    def test_data_folder_without_folder_fails(self) -> None:
        ini = self.base / "sims2.ini"
        ini.write_text(ini.read_text(encoding="utf-8").replace("data = zip", "data = folder"), encoding="utf-8")
        (self.base / "game" / "EP9" / "TSBin" / "Sims2EP9.exe").unlink()
        self.assertNotEqual(self.run_launcher().returncode, 0)

    def test_hash_mismatch_fails(self) -> None:
        (self.base / "game" / "EP9" / "TSBin" / "Sims2EP9.exe").write_bytes(b"BAD_EXE")
        self.assertNotEqual(self.run_launcher().returncode, 0)


if __name__ == "__main__":
    unittest.main()
