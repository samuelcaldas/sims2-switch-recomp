#!/usr/bin/env python3
"""Build and run android/tools/compat_process_check.c against switch/compat/compat_process.c."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCES = (ROOT / "android/tools/compat_process_check.c", ROOT / "switch/compat/compat_process.c")
ADR = ROOT / "docs/adr/0004-switch-m3-host-runtime-facts.md"
SUCCESS_TEXT = "compat_process checks passed"


def find_compiler():
    for name in ("cc", "clang", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    sys.exit("no C compiler (cc/clang/gcc) found")


def build(compiler, output):
    command = [compiler, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-D_GNU_SOURCE",
               "-I" + str(ROOT / "switch/compat/include"), "-I" + str(ROOT / "switch/compat"), *map(str, SOURCES), "-o", str(output), "-lpthread"]
    return subprocess.run(command, capture_output=True, text=True)


LIBNX_INCLUDE = re.compile(r'#\s*include\s*[<"](switch\.h|switch/[^>"]*)[>"]')
DECISION_ROWS = ("UTC offset", "CPU-time clocks", "ENOSYS", "gettid", "getpriority",
                 "MAP_SHARED", "mprotect")


def check_libnx_isolation():
    offenders = []
    for path in sorted((ROOT / "switch/compat").rglob("*")):
        if path.suffix in (".c", ".h") and path.name != "compat_nx.c" and LIBNX_INCLUDE.search(path.read_text()):
            offenders.append(str(path.relative_to(ROOT)))
    if offenders:
        sys.exit("only compat_nx.c may include libnx, found in: %s" % offenders)
    if not (ROOT / "switch/compat/compat_nx.c").is_file():
        sys.exit("missing switch/compat/compat_nx.c")


def decision_table_rows():
    text = ADR.read_text()
    section = text.split("## Semantic decisions", 1)[1].split("\n## ", 1)[0]
    return [line for line in section.splitlines() if line.startswith("|")]


def check_decision_table():
    rows = decision_table_rows()
    missing = [name for name in DECISION_ROWS if not any(line.split("|")[1].strip().startswith(name) for line in rows)]
    if missing:
        sys.exit("ADR 0004 Semantic decisions table lacks rows: %s" % missing)
    utc = [line for line in rows if line.split("|")[1].strip().startswith("UTC offset")][0]
    if "OWNER ACKNOWLEDGEMENT PENDING" not in utc:
        sys.exit("UTC offset row must carry OWNER ACKNOWLEDGEMENT PENDING")


def main():
    check_libnx_isolation()
    check_decision_table()
    compiler = find_compiler()
    with tempfile.TemporaryDirectory() as folder:
        output = Path(folder) / "compat_process_check"
        built = build(compiler, output)
        if built.returncode != 0:
            sys.exit("build failed:\n" + built.stderr)
        ran = subprocess.run([str(output)], capture_output=True, text=True)
    print(ran.stdout, end="")
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit("compat_process check failed:\n" + ran.stderr)
    print("PASS " + SUCCESS_TEXT)


if __name__ == "__main__":
    main()
