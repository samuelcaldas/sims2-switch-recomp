"""Build and exercise the host-side INI preflight."""
from pathlib import Path
import subprocess
import tempfile
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ("ini_parse", "ini_values", "mode_profile", "gfx_options", "gfx_presets", "gfx_ini", "status_report",
           "files_check", "edition_files", "preflight")

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    binary = root / "launcher"
    archive, index = root / "fixture.zip", root / "fixture.zmi"
    name = b"EP9/TSBin/Sims2EP9.exe"
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_STORED) as fixture:
        fixture.writestr(name.decode("ascii"), b"synthetic bytes")
        entry = fixture.getinfo(name.decode("ascii"))
        offset = entry.header_offset + 30 + len(name)
    index.write_bytes(struct.pack("<4sIQ32x", b"ZMI1", 1, archive.stat().st_size)
                      + struct.pack("<QQIIQH", offset, entry.file_size, entry.CRC, 0, 0, len(name)) + name)
    subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                    "-Iswitch/launcher", "-Iswitch/app", "-Iswitch/host", "-Iandroid/launcher/native",
                    "switch/tests/launcher.c", *(f"switch/launcher/{name}.c" for name in SOURCES),
                    "switch/host/sha256.c", "switch/host/file_system_posix.c", "android/launcher/native/zipmount.c",
                    "-o", str(binary)], cwd=ROOT, check=True)
    subprocess.run([str(binary), directory, str(archive), str(index)], check=True)
print("Switch INI, profile and preflight checks passed")
