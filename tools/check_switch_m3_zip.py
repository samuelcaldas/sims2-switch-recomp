#!/usr/bin/env python3
"""Check the Switch game-ZIP mount: the env handover (host test), the real zipmount.c in the runtime
sweep instead of the stub, and main.c preparing the mount before the boot."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_switch_runtime as R  # noqa: E402

TEST = ROOT / "android/tools/switch_zip_env_check.c"
MODULE = ROOT / "switch/runtime/switch_zip_env.c"
MAIN = ROOT / "switch/m3/src/main.c"


def build_and_run():
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "switch_zip_env_check"
        subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-O1", "-Iswitch/runtime", str(TEST), str(MODULE),
                        "-o", str(binary)], cwd=ROOT, check=True)
        subprocess.run([str(binary)], check=True)


def check_sources():
    names = {R.relative(path) for path in R.runtime_sources()}
    if "android/launcher/native/zipmount.c" not in names:
        sys.exit("the runtime sweep must compile the real zipmount.c")
    if (ROOT / "switch/runtime/switch_zipmount_stub.c").exists():
        sys.exit("switch_zipmount_stub.c must go: zipmount.c is the real mount")
    text = MAIN.read_text()
    if "switch_zip_env_prepare(" not in text or text.index("switch_zip_env_prepare(") > text.index("m3_boot_run(&deps)"):
        sys.exit("main.c must prepare the zip mount before m3_boot_run")


def main():
    build_and_run()
    check_sources()
    print("switch m3 zip OK")


if __name__ == "__main__":
    main()
