#!/usr/bin/env python3
"""Check the switch/compat wrapper headers: host-libc declarations survive and the shim values are right."""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPAT = ROOT / "switch/compat"
TEST = ROOT / "android/tools/compat_wrapper_check.c"
HEADERS = ("sched.h", "time.h", "unistd.h", "fnmatch.h", "pthread.h", "sys/resource.h")
SUCCESS_TEXT = "compat_wrapper checks passed"
FLAGS = ["-std=gnu11", "-Wall", "-Wextra", "-Werror", "-D_GNU_SOURCE"]


def find_compiler():
    for name in ("cc", "clang", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    sys.exit("no C compiler (cc/clang/gcc) found")


def run(command):
    return subprocess.run(command, capture_output=True, text=True)


def preprocessed_lines(compiler, header, wrapped):
    include = ["-I" + str(COMPAT / "include")] if wrapped else []
    source = "#include <%s>\n" % header
    result = subprocess.run([compiler, "-E", "-P", "-x", "c", *FLAGS[-1:], *include, "-"], input=source,
                            capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit("preprocess failed for %s:\n%s" % (header, result.stderr))
    return {re.sub(r"\s+", " ", line).strip() for line in result.stdout.splitlines() if line.strip()}


def check_supersets(compiler):
    for header in HEADERS:
        missing = preprocessed_lines(compiler, header, False) - preprocessed_lines(compiler, header, True)
        if missing:
            sys.exit("wrapper for %s drops host declarations: %s" % (header, sorted(missing)[:3]))
        print("OK superset %s" % header)


def build(compiler, output, wrapped, redirect):
    command = [compiler, *FLAGS, str(TEST), "-o", str(output), "-lpthread"]
    if wrapped:
        command += ["-I" + str(COMPAT / "include"), "-I" + str(COMPAT)]
    if redirect:
        command += ["-DSWITCH_COMPAT_REDIRECT", str(COMPAT / "compat_wrappers.c")]
    built = run(command)
    if built.returncode != 0:
        sys.exit("build failed (wrapped=%s redirect=%s):\n%s" % (wrapped, redirect, built.stderr))
    return run([str(output)])


def check_same_behaviour(compiler, folder):
    plain = build(compiler, Path(folder) / "plain", False, False)
    wrapped = build(compiler, Path(folder) / "wrapped", True, False)
    if (plain.returncode, plain.stdout) != (wrapped.returncode, wrapped.stdout):
        sys.exit("wrapper headers changed host-libc behaviour:\n%s\n--\n%s" % (plain.stdout, wrapped.stdout))
    print("OK same output with and without wrappers")


def check_values(compiler, folder):
    ran = build(compiler, Path(folder) / "redirect", True, True)
    print(ran.stdout, end="")
    if ran.returncode != 0 or SUCCESS_TEXT not in ran.stdout:
        sys.exit("compat_wrapper check failed:\n" + ran.stderr)


def main():
    compiler = find_compiler()
    check_supersets(compiler)
    with tempfile.TemporaryDirectory() as folder:
        check_same_behaviour(compiler, folder)
        check_values(compiler, folder)
    print("PASS " + SUCCESS_TEXT)


if __name__ == "__main__":
    main()
