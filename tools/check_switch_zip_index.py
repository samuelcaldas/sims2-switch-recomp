#!/usr/bin/env python3
"""Check tools/build_switch_zip_index.py: a stored ZIP's index opens with zipmount.c (host build) and every
file resolves; compressed, unsafe and duplicate entries are refused."""
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_switch_zip_index as index  # noqa: E402

TEST = ROOT / "android/tools/zip_index_check.c"
ZIPMOUNT = ROOT / "android/launcher/native/zipmount.c"
FILES = {"EP9/TSData/Res/a.txt": b"alpha", "EP9/TSData/Res/b.txt": b"bravo bravo", "Base/TSData/c.dat": b"charlie"}


def write_zip(path, files, method=zipfile.ZIP_STORED, directories=("EP9/", "EP9/TSData/")):
    with zipfile.ZipFile(path, "w", method) as archive:
        for name in directories:
            archive.writestr(name, b"")
        for name, data in files.items():
            archive.writestr(name, data)


def expect_refused(label, folder, files, method=zipfile.ZIP_STORED):
    archive = Path(folder) / (label + ".zip")
    write_zip(archive, files, method)
    try:
        index.build_index(archive, Path(folder) / (label + ".zmi"))
    except index.IndexError_ as error:
        return str(error)
    sys.exit("FAIL: %s archive was indexed" % label)


def round_trip(folder):
    archive, out = Path(folder) / "game.zip", Path(folder) / "game.zmi"
    write_zip(archive, FILES)
    count = index.build_index(archive, out)
    assert count == 3, count
    binary = Path(folder) / "zip_index_check"
    subprocess.run(["cc", "-std=gnu11", "-Wall", "-O1", "-Iandroid/launcher/native", str(TEST), str(ZIPMOUNT),
                    "-o", str(binary)], cwd=ROOT, check=True)
    subprocess.run([str(binary), str(archive), str(out)], check=True)


def main():
    with tempfile.TemporaryDirectory() as folder:
        round_trip(folder)
        expect_refused("deflated", folder, FILES, zipfile.ZIP_DEFLATED)
        expect_refused("unsafe", folder, {"../evil.txt": b"x"})
        expect_refused("duplicate", folder, {"A/x.txt": b"1", "a/X.txt": b"2"})
    print("switch zip index OK")


if __name__ == "__main__":
    main()
