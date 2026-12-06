"""Exercise framebuffer statistics without a GPU or game data."""
from pathlib import Path
import subprocess
import re
import tempfile

ROOT = Path(__file__).resolve().parents[1]
gl_source = (ROOT / "switch/runtime/switch_frame_stats_gl.c").read_text()
match = re.search(r"static const uint64_t sample_frames\[\] = \{([^}]*)\};", gl_source)
assert match, "missing constant frame statistics sample table"
frames = tuple(int(value.strip()) for value in match.group(1).split(",") if value.strip())
assert frames == (30, 120, 600, 1800, 3600), f"unexpected frame statistics samples: {frames}"
assert "frame_should_sample(frame)" in gl_source, "capture must use the constant sample table"
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "frame_stats"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Iswitch/runtime",
                    "switch/tests/frame_stats.c", "switch/runtime/switch_frame_stats.c",
                    "-o", str(binary)], cwd=ROOT, check=True)
    subprocess.run([str(binary)], check=True)
print("frame stats host checks passed")
