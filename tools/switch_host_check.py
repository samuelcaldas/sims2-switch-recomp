"""Shared driver for Switch host checks: compile C probes from switch/tests against switch/app.

Each check script calls `run_probe(name, probe_source, app_sources)`: it builds with the system C
compiler (-Wall -Wextra -Werror), runs the probe and requires "<name> checks passed" in stdout.
Not a check itself (the aggregate only globs check_*.py).
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "switch/app"
TESTS = ROOT / "switch/tests"
HOST = ROOT / "switch/host"
PROBE_SRC = ROOT / "switch/app_probe/src"
COMPILER_NAMES = ("cc", "gcc", "clang")


def find_compiler():
    for name in COMPILER_NAMES:
        path = shutil.which(name)
        if path:
            return path
    sys.exit("no C compiler (cc/gcc/clang) found")


def require_files(paths):
    missing = [str(path.relative_to(ROOT)) for path in paths if not path.is_file()]
    if missing:
        sys.exit("missing files: " + ", ".join(missing))


def require_header_words(header, words):
    text = header.read_text(encoding="utf-8")
    absent = [word for word in words if word not in text]
    if absent:
        sys.exit("%s lacks documentation words: %s" % (header.name, ", ".join(absent)))


def forbid_text(paths, tokens):
    for path in paths:
        text = path.read_text(encoding="utf-8")
        found = [token for token in tokens if token in text]
        if found:
            sys.exit("%s must not contain %s" % (path.name, ", ".join(found)))


def build(probe_source, app_sources, output):
    command = [find_compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-UNDEBUG",
               "-I" + str(APP), "-I" + str(HOST), "-I" + str(PROBE_SRC), "-I" + str(TESTS), str(probe_source),
               *map(str, app_sources), "-lm", "-pthread", "-o", str(output)]
    return subprocess.run(command, capture_output=True, text=True)


def run_probe(name, probe_name, app_names, host_names=(), extra_sources=()):
    probe_source = TESTS / probe_name
    app_sources = [APP / source for source in app_names] + [HOST / source for source in host_names] + [ROOT / source for source in extra_sources]
    require_files([probe_source, *app_sources])
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / name
        built = build(probe_source, app_sources, probe)
        if built.returncode != 0:
            sys.exit("compile failed:\n" + built.stderr.strip())
        ran = subprocess.run([str(probe)], capture_output=True, text=True)
    sys.stdout.write(ran.stdout)
    sys.stderr.write(ran.stderr)
    if ran.returncode != 0 or (name + " checks passed") not in ran.stdout:
        sys.exit("%s check failed (exit %d)" % (name, ran.returncode))
