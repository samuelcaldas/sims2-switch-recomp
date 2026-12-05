"""Scan tools/*.py for non-deterministic calls (datetime.now, time.time, random, uuid, os.environ) without allowlist."""
import argparse
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TOOLS = REPO / "tools"
ALLOWLIST_PATH = TOOLS / "determinism_allowlist.json"

PATTERNS = {
    "datetime.now": re.compile(r"\bdatetime\.now\b"),
    "time.time": re.compile(r"\btime\.time\b"),
    "random": re.compile(r"\brandom\.(?:random|randint|choice|shuffle|randrange)\b"),
    "uuid": re.compile(r"\buuid\.uuid[14]\b"),
    "os.environ": re.compile(r"\bos\.environ\b"),
}


def load_allowlist(path):
    if not path.is_file():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def scan_tools(tools_dir, allowlist):
    violations = []
    for py_file in sorted(tools_dir.glob("*.py")):
        rel = py_file.name
        if rel == "check_determinism.py":
            continue
        allowed = set(allowlist.get(rel, {}).get("rules", []))
        text = py_file.read_text(encoding="utf-8", errors="replace")
        for rule, regex in PATTERNS.items():
            if rule in allowed:
                continue
            for idx, line in enumerate(text.splitlines(), 1):
                if regex.search(line):
                    violations.append(f"{rel}:{idx}: {rule}")
    return violations


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools-dir", type=Path, default=TOOLS)
    parser.add_argument("--allowlist", type=Path, default=ALLOWLIST_PATH)
    args = parser.parse_args(argv)

    allowlist = load_allowlist(args.allowlist)
    violations = scan_tools(args.tools_dir, allowlist)
    if violations:
        for v in violations[:20]:
            print(f"FAIL: {v}", file=sys.stderr)
        if len(violations) > 20:
            print(f"... and {len(violations) - 20} more", file=sys.stderr)
        return 1
    print("determinism lint OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
