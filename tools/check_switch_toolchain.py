"""Check the Switch toolchain helpers and that the image base is digest-pinned."""
from pathlib import Path
import switch_toolchain

DOCKERFILE = Path(__file__).resolve().parent.parent / "docker" / "switch" / "Dockerfile"


def check_parse_packages():
    parsed = switch_toolchain.parse_packages("libnx 4.8.0-1\nswitch-mesa 24.0-1\n")
    assert parsed == {"libnx": "4.8.0-1", "switch-mesa": "24.0-1"}, parsed
    assert switch_toolchain.parse_packages("") == {}
    assert switch_toolchain.parse_packages("  \nlonely\n") == {}


def check_missing_required():
    assert switch_toolchain.missing_required({"libnx": "1"}) == ["devkitA64", "switch-mesa"]
    full = {"libnx": "1", "switch-mesa": "1", "devkitA64": "1"}
    assert switch_toolchain.missing_required(full) == []


def check_require_docker():
    try:
        switch_toolchain.require_docker("no-such-context")
    except SystemExit as error:
        assert "no-such-context" in str(error.code), error.code
        return
    raise AssertionError("require_docker did not exit for a missing context")


def check_dockerfile_pinned():
    from_lines = [l for l in DOCKERFILE.read_text().splitlines() if l.startswith("FROM ")]
    assert len(from_lines) == 1 and "@sha256:" in from_lines[0], from_lines


def main():
    check_parse_packages()
    check_missing_required()
    check_require_docker()
    check_dockerfile_pinned()
    print("switch toolchain checks passed")


if __name__ == "__main__":
    main()
