"""Check Switch emulator runner input validation (no emulator or Docker needed)."""
import os
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
RUNNER = TOOLS / "run_switch_emulator.py"
SECRET = "SECRETMARKER"
EXIT_INVALID_INPUT = 2
VALID_TIMEOUT = 30
DOCKERFILE = TOOLS.parent / "docker" / "switch" / "emulator" / "Dockerfile"
DIGEST_MARK = "@sha256:"

sys.path.insert(0, str(TOOLS))


def make_nro(root):
    nro = root / "app.nro"
    nro.write_bytes(b"\0" * 16 + b"NRO0")
    return nro


def make_keys(root, name, readable=True):
    keys = root / name
    keys.mkdir()
    prod = keys / "prod.keys"
    prod.write_text("header_key = %s\n" % SECRET)
    if not readable:
        prod.chmod(0)
    return keys


def invalid_cases(root):
    nro = make_nro(root)
    good = make_keys(root, "good")
    empty = root / "empty"
    empty.mkdir()
    return {
        "missing keys dir": (nro, root / "absent", VALID_TIMEOUT),
        "empty keys dir": (nro, empty, VALID_TIMEOUT),
        "unreadable prod.keys": (nro, make_keys(root, "locked", readable=False), VALID_TIMEOUT),
        "missing nro": (root / "absent.nro", good, VALID_TIMEOUT),
        "zero timeout": (nro, good, 0),
    }


def check_validate_inputs(cases):
    import run_switch_emulator
    for label, (nro, keys, timeout) in cases.items():
        try:
            run_switch_emulator.validate_inputs(nro, keys, timeout)
        except ValueError as error:
            assert SECRET not in str(error), "%s: key contents leaked" % label
            continue
        raise AssertionError("%s: validate_inputs accepted invalid input" % label)


def check_cli_exit_codes(cases):
    for label, (nro, keys, timeout) in cases.items():
        result = subprocess.run([sys.executable, str(RUNNER), "--nro", str(nro),
                                 "--keys", str(keys), "--timeout", str(timeout)],
                                capture_output=True, text=True)
        assert result.returncode == EXIT_INVALID_INPUT, \
            "%s: exit %d, expected %d" % (label, result.returncode, EXIT_INVALID_INPUT)
        assert SECRET not in result.stdout + result.stderr, "%s: key contents leaked" % label


def check_base_image_pinned():
    from_lines = [line for line in DOCKERFILE.read_text().splitlines() if line.startswith("FROM ")]
    assert from_lines, "no FROM line in %s" % DOCKERFILE
    for line in from_lines:
        assert DIGEST_MARK in line, "base image not pinned by digest: %s" % line


def main():
    check_base_image_pinned()
    if os.geteuid() == 0:
        raise SystemExit("run as non-root: root ignores the unreadable prod.keys case")
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        cases = invalid_cases(root)
        try:
            check_validate_inputs(cases)
            check_cli_exit_codes(cases)
        finally:
            (root / "locked" / "prod.keys").chmod(stat.S_IRUSR | stat.S_IWUSR)
    print("switch emulator runner checks OK")


if __name__ == "__main__":
    main()
