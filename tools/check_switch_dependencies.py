"""Check the libnx submodule is recorded in dependencies.json and .gitmodules and pinned."""
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIBNX_URL = "https://github.com/switchbrew/libnx.git"
LIBNX_DIRECTORY = "reference/libnx"
REQUIRED_FIELDS = ("url", "revision", "directory", "license", "submodule")


def load_libnx_record():
    records = json.loads((ROOT / "dependencies.json").read_text())
    assert "libnx" in records, "dependencies.json has no libnx entry"
    return records["libnx"]


def check_record(record):
    missing = [field for field in REQUIRED_FIELDS if field not in record]
    assert not missing, f"libnx entry lacks {missing}"
    assert record["url"] == LIBNX_URL, record["url"]
    assert record["directory"] == LIBNX_DIRECTORY, record["directory"]
    assert record["license"] == "ISC", record["license"]
    assert record["submodule"] is True, record["submodule"]


def check_gitmodules():
    text = (ROOT / ".gitmodules").read_text()
    assert f'[submodule "{LIBNX_DIRECTORY}"]' in text, "no libnx section in .gitmodules"
    assert f"url = {LIBNX_URL}" in text, "libnx url missing from .gitmodules"


def check_pinned_revision(record):
    result = subprocess.run(
        ["git", "-C", str(ROOT / LIBNX_DIRECTORY), "rev-parse", "HEAD"],
        capture_output=True, text=True,
    )
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == record["revision"], (result.stdout, record["revision"])


def main():
    record = load_libnx_record()
    check_record(record)
    check_gitmodules()
    check_pinned_revision(record)
    print("switch dependency checks passed")


if __name__ == "__main__":
    main()
