"""Check deterministic input.txt replay with the host compiler."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

with tempfile.TemporaryDirectory() as directory:
    program = Path(directory) / "input"
    subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                    "-Iswitch/app", "-Iswitch/host", "switch/tests/input_script.c",
                    "switch/host/input_script.c", "switch/host/hid_snapshot.c",
                    "switch/app/input_frame.c", "-o", str(program)], cwd=ROOT, check=True)
    subprocess.run([str(program)], check=True)
