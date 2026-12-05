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
    "non_atomic_write": re.compile(r'build/[^\n]*(?:\.write_text|\.write_bytes|open\([^\n]*["\']w)'),
}


def load_allowlist(path):
    if not path.is_file():
        return {}
    return json.loads(path.read_text(encoding="utf-8"))


def scan_tools(tools_dir, allowlist):
    violations = []
    seen_files = set()
    for py_file in sorted(tools_dir.glob("*.py")):
        rel = py_file.name
        if rel in ("check_determinism.py", "check_switch_determinism.py"):
            continue
        seen_files.add(rel)
        allowed = set(allowlist.get(rel, {}).get("rules", []))
        text = py_file.read_text(encoding="utf-8", errors="replace")
        matched_rules = set()
        for rule, regex in PATTERNS.items():
            for idx, line in enumerate(text.splitlines(), 1):
                if regex.search(line):
                    matched_rules.add(rule)
                    if rule not in allowed:
                        violations.append(f"{rel}:{idx}: {rule}")
        for stale in sorted(allowed - matched_rules):
            violations.append(f"{rel}: stale allowlist rule '{stale}'")
    for fname in sorted(set(allowlist.keys()) - seen_files):
        violations.append(f"{fname}: stale allowlist file entry")
    return violations


def report_violations(violations):
    for v in violations[:20]:
        print(f"FAIL: {v}", file=sys.stderr)
    if len(violations) > 20:
        print(f"... and {len(violations) - 20} more", file=sys.stderr)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tools-dir", type=Path, default=TOOLS)
    parser.add_argument("--allowlist", type=Path, default=ALLOWLIST_PATH)
    args = parser.parse_args(argv)
    violations = scan_tools(args.tools_dir, load_allowlist(args.allowlist))
    if violations:
        report_violations(violations)
        return 1
    print("determinism lint OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
