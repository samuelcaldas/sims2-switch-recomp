"""Exercise the Switch PCM mixer using the host compiler."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

with tempfile.TemporaryDirectory() as directory:
    program = Path(directory) / "audio"
    subprocess.run(["cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Iswitch/audio",
                    "switch/tests/audio.c", "switch/audio/mixer.c", "switch/audio/null_sink.c",
                    "switch/audio/stall_watchdog.c", "-o", str(program)],
                   cwd=ROOT, check=True)
    subprocess.run([str(program)], check=True)
