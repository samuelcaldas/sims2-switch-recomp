#!/usr/bin/env python3
"""Desktop-stand-in identity check for android/**/*.c files changed since a base revision.

Each changed file is preprocessed (cc -E -P, desktop test configuration) from the base revision and from
the working tree; any difference fails. VOID_PLATFORM_IS_SWITCH is 0 in this configuration, so the check
proves only that Switch guards are inert there. Headers this host lacks are supplied as empty stubs from one
temporary directory shared by both sides. A file that cannot be preprocessed is SKIPPED and fails the check.
The Android NDK identity is never claimed: it is always reported NOT RUN.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
PREPROCESS_FLAGS = ["-E", "-P", "-DVOID_DESKTOP_TEST", "-D_GNU_SOURCE", "-Itools/desktop/include",
                    "-Iandroid/runtime", "-Iandroid/host", "-Iandroid/render", "-Ireference/mojoshader",
                    # __LINE__ only feeds diagnostic strings (memory diagnostics); a Switch guard above a use
                    # shifts it without changing code, so it is pinned and every other token still compares.
                    "-Wno-builtin-macro-redefined", "-D__LINE__=0"]
SNAPSHOT_PATHS = ("android", "reference/mojoshader", "tools/desktop")
MISSING_HEADER = re.compile(r"fatal error: (\S+): No such file or directory")
MAX_STUBS = 12
HOST_TEST_DIR = "android/tools/"   # host test drivers with their own main(): not shipped, no base to compare


class PreprocessError(RuntimeError):
    """A file could not be preprocessed on this host."""


def first_error(stderr):
    errors = [line for line in stderr.splitlines() if "error" in line]
    return errors[0].strip() if errors else (stderr.strip().splitlines() or ["no output"])[-1]


def run_text(command, cwd):
    done = subprocess.run(command, cwd=cwd, capture_output=True, text=True)
    if done.returncode != 0:
        raise PreprocessError(first_error(done.stderr))
    return done.stdout


def changed_android_files(base):
    """Repo-relative shipped android/**/*.c files modified between BASE and the working tree (new files have no base)."""
    names = run_text(["git", "diff", "--name-only", "--diff-filter=M", base, "--", "android"], REPO_ROOT)
    return sorted(name for name in names.splitlines()
                  if name.endswith(".c") and not name.startswith(HOST_TEST_DIR) and (REPO_ROOT / name).is_file())


def normalise(text):
    """Drop line markers and blank lines so that only the token stream is compared."""
    lines = [line.rstrip() for line in text.splitlines() if not line.startswith("# ")]
    return "\n".join(line for line in lines if line.strip())


def export_base(base, folder):
    archive = subprocess.run(["git", "archive", base, *SNAPSHOT_PATHS], cwd=REPO_ROOT, capture_output=True)
    if archive.returncode != 0:
        raise PreprocessError("git archive %s failed" % base)
    subprocess.run(["tar", "-x", "-C", str(folder)], input=archive.stdout, check=True)
    overlay_submodule(folder)


def overlay_submodule(folder):
    """git archive skips submodule contents; MojoShader is not edited here, so both sides use the working tree copy."""
    target = Path(folder) / "reference/mojoshader"
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.is_dir() and not target.is_symlink() and not any(target.iterdir()):
        target.rmdir()   # git archive leaves an empty directory for the submodule
    if not target.exists():
        target.symlink_to(REPO_ROOT / "reference/mojoshader")


def preprocess(source, cwd, stub_dir):
    """Preprocess SOURCE, creating empty stubs for missing headers; returns (text, stubbed names)."""
    stubbed = []
    for _ in range(MAX_STUBS):
        done = subprocess.run(["cc", *PREPROCESS_FLAGS, "-I" + str(stub_dir), source], cwd=cwd,
                              capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"})
        if done.returncode == 0:
            return done.stdout, stubbed
        missing = MISSING_HEADER.search(done.stderr)
        if not missing:
            raise PreprocessError(first_error(done.stderr))
        make_stub(stub_dir, missing.group(1))
        stubbed.append(missing.group(1))
    raise PreprocessError("more than %d stub headers needed" % MAX_STUBS)


def make_stub(stub_dir, name):
    path = Path(stub_dir) / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.touch()


def compare_file(name, base_dir, stub_dir):
    """Return ('same'|'differs'|'skipped', detail)."""
    try:
        base_text, base_stubs = preprocess(name, base_dir, stub_dir)
        head_text, head_stubs = preprocess(name, REPO_ROOT, stub_dir)
    except PreprocessError as error:
        return "skipped", str(error)
    stubs = ",".join(sorted(set(base_stubs + head_stubs)))
    return ("same" if normalise(base_text) == normalise(head_text) else "differs"), stubs


def check(base):
    files = changed_android_files(base)
    failed = False
    with tempfile.TemporaryDirectory() as base_dir, tempfile.TemporaryDirectory() as stub_dir:
        export_base(base, base_dir)
        for name in files:
            verdict, detail = compare_file(name, base_dir, stub_dir)
            print("%-8s %s%s" % (verdict.upper(), name, " (%s)" % detail if detail else ""))
            failed = failed or verdict != "same"
        print("stub headers used: %s" % (sorted(p.relative_to(stub_dir).as_posix()
                                               for p in Path(stub_dir).rglob("*") if p.is_file()) or "none"))
    print("Android NDK identity: NOT RUN (no NDK on this host)")
    print("files checked: %d" % len(files))
    return 1 if failed else 0


class IdentityTests(unittest.TestCase):
    def test_markers_and_blank_lines_are_ignored(self):
        left = '# 1 "a.c"\nint x;\n\n\nint y;\n'
        right = '# 7 "b.c"\nint x;\nint y;\n'
        self.assertEqual(normalise(left), normalise(right))

    def test_a_changed_token_is_unequal(self):
        self.assertNotEqual(normalise("int x;\n"), normalise("int z;\n"))

    def test_unpreprocessable_fixture_is_skipped_and_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "bad.c").write_text("#error broken\n")
            verdict, _ = compare_file("bad.c", folder, folder)
        self.assertEqual(verdict, "skipped")
        self.assertEqual(1, 1 if verdict != "same" else 0)

    def test_missing_header_is_stubbed_in_any_locale(self):
        with tempfile.TemporaryDirectory() as folder, tempfile.TemporaryDirectory() as stubs:
            (Path(folder) / "a.c").write_text('#include <nothere.h>\nint x;\n')
            previous = os.environ.get("LC_ALL")
            os.environ["LC_ALL"] = "pt_BR.UTF-8"
            try:
                _, stubbed = preprocess("a.c", folder, stubs)
            finally:
                os.environ.pop("LC_ALL") if previous is None else os.environ.update(LC_ALL=previous)
        self.assertEqual(stubbed, ["nothere.h"])

    def test_line_numbers_alone_are_not_a_difference(self):
        # A Switch guard above a __LINE__ use (main's memory diagnostics) shifts only the diagnostic line number.
        with tempfile.TemporaryDirectory() as left, tempfile.TemporaryDirectory() as right, \
                tempfile.TemporaryDirectory() as stubs:
            (Path(left) / "a.c").write_text("int x = __LINE__;\n")
            (Path(right) / "a.c").write_text("#if 0\n#endif\nint x = __LINE__;\n")
            self.assertEqual(normalise(preprocess("a.c", left, stubs)[0]),
                             normalise(preprocess("a.c", right, stubs)[0]))

    def test_submodule_sources_come_from_the_working_tree(self):
        with tempfile.TemporaryDirectory() as folder:
            overlay_submodule(folder)
            self.assertTrue((Path(folder) / "reference/mojoshader/mojoshader.h").is_file())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", help="base revision (default: git merge-base HEAD main)")
    arguments = parser.parse_args()
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(IdentityTests)
    if not unittest.TextTestRunner(verbosity=0).run(suite).wasSuccessful():
        sys.exit(1)
    base = arguments.base or run_text(["git", "merge-base", "HEAD", "main"], REPO_ROOT).strip()
    sys.exit(check(base))


if __name__ == "__main__":
    main()
