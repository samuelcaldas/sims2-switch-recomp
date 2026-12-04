#!/usr/bin/env python3
"""Write the "ZMI1" index (android/launcher/native/zipmount.h, StoredArchive.java) of a stored game ZIP.

The Switch runtime mounts the ZIP read-only and finds files through this index instead of extracting the
archive. Only the central directory and the local headers are read; file contents are never read. The ZIP
is untrusted: run with python3 -I. Every file must be stored (method 0); compressed, encrypted, unsafe or
case-duplicate entries are refused, because the Switch build has no sidecar folder.

Usage: python3 -I tools/build_switch_zip_index.py --zip GAME.zip --out DIR/game.zmi
"""
import argparse
import calendar
import hashlib
import struct
import sys
import zipfile
from pathlib import Path, PurePosixPath

MAGIC = b"ZMI1"
LOCAL_HEADER = struct.Struct("<4sHHHHHIIIHH")
LOCAL_SIGNATURE = b"PK\x03\x04"
MAX_PATH = 0xFFFF


class IndexError_(Exception):
    """The archive cannot be mounted through an index."""


def safe_path(name):
    """The entry's relative '/' path, or IndexError_ for absolute or parent-escaping names."""
    path = PurePosixPath(name.replace("\\", "/"))
    if path.is_absolute() or ".." in path.parts or not path.parts:
        raise IndexError_("unsafe entry name: %r" % name)
    return str(path)


def data_offset(stream, info):
    """Offset of the entry's bytes: after its local header, whose name and extra lengths may differ."""
    stream.seek(info.header_offset)
    header = stream.read(LOCAL_HEADER.size)
    if len(header) != LOCAL_HEADER.size or header[:4] != LOCAL_SIGNATURE:
        raise IndexError_("bad local header for %r" % info.filename)
    fields = LOCAL_HEADER.unpack(header)
    return info.header_offset + LOCAL_HEADER.size + fields[9] + fields[10]


def modification_ms(info):
    try:
        return calendar.timegm(info.date_time + (0, 0, 0)) * 1000
    except (ValueError, OverflowError):
        return 0


def check_entry(info):
    if info.flag_bits & 0x1:
        raise IndexError_("encrypted entry: %r" % info.filename)
    if info.compress_type != zipfile.ZIP_STORED or info.compress_size != info.file_size:
        raise IndexError_("compressed entry (no sidecar on Switch): %r" % info.filename)


def records(archive, stream):
    """(path, offset, info) for every file, sorted by the lookup key; refuses case duplicates."""
    found = []
    for info in archive.infolist():
        if info.is_dir():
            continue
        check_entry(info)
        found.append((safe_path(info.filename), data_offset(stream, info), info))
    found.sort(key=lambda item: item[0].lower())
    for before, after in zip(found, found[1:]):
        if before[0].lower() == after[0].lower():
            raise IndexError_("duplicate path ignoring case: %r" % after[0])
    return found


def fingerprint(archive):
    digest = hashlib.sha256()
    for info in archive.infolist():
        digest.update(info.filename.encode("utf-8"))
        for value in (info.compress_type, info.CRC, info.compress_size, info.file_size, info.header_offset):
            digest.update(struct.pack("<Q", value))
    return digest.digest()


def encode(found, archive_size, print_):
    parts = [MAGIC, struct.pack("<IQ", len(found), archive_size), print_]
    for path, offset, info in found:
        name = path.encode("utf-8")
        if len(name) > MAX_PATH:
            raise IndexError_("path too long: %r" % path)
        parts.append(struct.pack("<QQIIQH", offset, info.file_size, info.CRC, 0, modification_ms(info), len(name)))
        parts.append(name)
    return b"".join(parts)


def build_index(zip_path, out_path):
    """Write the index of zip_path to out_path (via a .part file); returns the number of files."""
    try:
        with open(zip_path, "rb") as stream, zipfile.ZipFile(stream) as archive:
            found = records(archive, stream)
            data = encode(found, Path(zip_path).stat().st_size, fingerprint(archive))
    except (zipfile.BadZipFile, OSError) as error:
        raise IndexError_("cannot read %s: %s" % (zip_path, error)) from error
    part = Path(str(out_path) + ".part")
    part.write_bytes(data)
    part.replace(out_path)
    return len(found)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zip", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    arguments = parser.parse_args(argv)
    try:
        count = build_index(arguments.zip, arguments.out)
    except IndexError_ as error:
        print("FAIL: %s" % error)
        return 1
    print("indexed %d stored files into %s" % (count, arguments.out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
