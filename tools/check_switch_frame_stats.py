"""Exercise framebuffer statistics without a GPU or game data."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "frame_stats"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Iswitch/runtime",
                    "switch/tests/frame_stats.c", "switch/runtime/switch_frame_stats.c",
                    "-o", str(binary)], cwd=ROOT, check=True)
    subprocess.run([str(binary)], check=True)
print("frame stats host checks passed")
