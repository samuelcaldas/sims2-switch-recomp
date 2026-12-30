#!/usr/bin/env python3
"""List what a push would publish and stop on forbidden files, secret-looking text and big files.

Usage:   python3 -I tools/prepush_scan.py [--base origin/main] [--head main] [--skip upstream/main]
         --skip leaves out commits that are already public in the upstream repository.
Env:     none.
Output:  outputs/prepush_scan/<timestamp>.json (all findings; secret text is never written, only its place).
Exit:    0 clean, 1 findings.
"""
import argparse
import json
import re
import subprocess
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAX_BYTES = 5 << 20
FORBIDDEN_NAME = re.compile(
    r"(^|/)(\.env(?!\.example$)[^/]*|prod\.keys|title\.keys|token\.txt|credentials[^/]*)$"
    r"|\.(nro|nsp|nca|xci|exe|dll|package|pem|key|p12|jks|keystore|apk|obb|iso|zip|7z|rar|nacp)$", re.IGNORECASE)
SECRET_TEXT = {
    "private-key": re.compile(rb"-----BEGIN [A-Z ]*PRIVATE KEY-----"),
    "github-token": re.compile(rb"\b(gh[pousr]_[A-Za-z0-9]{36}|github_pat_[A-Za-z0-9_]{40,})"),
    "aws-key": re.compile(rb"\bAKIA[0-9A-Z]{16}\b"),
    "api-key": re.compile(rb"\b(sk-[A-Za-z0-9_-]{24,}|AIza[0-9A-Za-z_-]{35}|xox[abprs]-[0-9A-Za-z-]{10,})"),
    "switch-key-line": re.compile(rb"(?m)^\s*(\w*_key(_\w+)?|header_key)\s*=\s*[0-9a-fA-F]{32,}\s*$"),
    "password": re.compile(rb"(?i)\b(password|passwd|secret|api_key)\s*[=:]\s*['\"][^'\"\s${}<>]{8,}['\"]"),
    "console-serial": re.compile(rb"\bX[AKTW][A-Z][0-9]{11}\b"),
}


def git(*arguments: str, data: bytes | None = None) -> bytes:
    return subprocess.run(["git", *arguments], cwd=ROOT, input=data, check=True, stdout=subprocess.PIPE).stdout


def new_blobs(base: str, head: str, skip: list[str]) -> dict[str, str]:
    """Object id to path, for every object the push adds (history included, not only the last tree)."""
    listing = git("rev-list", "--objects", head, "--not", base, *skip).decode(errors="replace")
    pairs = (line.split(" ", 1) for line in listing.splitlines() if " " in line)
    return {name: path for name, path in pairs if path}


def scan_blob(name: str, path: str, size: int) -> list[dict]:
    findings = []
    if FORBIDDEN_NAME.search(path):
        findings.append({"rule": "forbidden-name", "path": path, "blob": name})
    if size > MAX_BYTES:
        findings.append({"rule": "big-file", "path": path, "blob": name, "bytes": size})
    content = git("cat-file", "blob", name)
    for rule, pattern in SECRET_TEXT.items():
        for match in pattern.finditer(content):
            findings.append({"rule": rule, "path": path, "blob": name, "line": content.count(b"\n", 0, match.start()) + 1})
    return findings


def scan(base: str, head: str, skip: list[str]) -> tuple[int, list[dict]]:
    paths = new_blobs(base, head, skip)
    checked = git("cat-file", "--batch-check=%(objectname) %(objecttype) %(objectsize)",
                  data="\n".join(paths).encode()).decode()
    blobs = [line.split() for line in checked.splitlines() if " blob " in line]
    findings = [item for name, _, size in blobs for item in scan_blob(name, paths[name], int(size))]
    return len(blobs), findings


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", default="origin/main")
    parser.add_argument("--head", default="main")
    parser.add_argument("--skip", action="append", default=[])
    arguments = parser.parse_args()
    count, findings = scan(arguments.base, arguments.head, arguments.skip)
    folder = ROOT / "outputs/prepush_scan"
    folder.mkdir(parents=True, exist_ok=True)
    report = folder / f"{datetime.now():%Y-%m-%d_%H%M%S}.json"
    report.write_text(json.dumps({"base": arguments.base, "head": git("rev-parse", arguments.head).decode().strip(),
                                  "blobs": count, "findings": findings}, indent=2) + "\n", encoding="utf-8")
    for item in findings:
        print(item["rule"], item["path"], item.get("line", item.get("bytes", "")))
    print(f"{count} blobs, {len(findings)} findings: {report}")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
