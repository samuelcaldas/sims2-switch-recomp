#!/usr/bin/env python3
"""Host unit tests for tools/analyze_pcm.py (TDD)."""
from __future__ import annotations

import json
import math
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SCRIPT = TOOLS / "analyze_pcm.py"
RATE = 48000


def write_pcm(path: Path, samples_lr: list[tuple[int, int]]) -> None:
    data = b"".join(struct.pack("<hh", l, r) for l, r in samples_lr)
    path.write_bytes(data)


class AnalyzePcmTest(unittest.TestCase):
    def test_synthetic_sine_440hz_passes_expect_freq(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pcm = Path(tmp) / "sine.raw"
            frames = [(int(8000 * math.sin(2 * math.pi * 440 * i / RATE)),) * 2 for i in range(RATE // 4)]
            write_pcm(pcm, frames)
            proc = subprocess.run(
                [sys.executable, "-I", str(SCRIPT), str(pcm), "--expect-freq", "440", "--tol", "5"],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            res = json.loads(proc.stdout)
            self.assertEqual(res["frames"], RATE // 4)
            self.assertAlmostEqual(res["nonzero_pct"], 100.0, delta=2.0)
            self.assertEqual(res["max_amplitude"], 8000)
            self.assertTrue(res["lr_identical"])
            self.assertAlmostEqual(res["dominant_freq_hz"], 440.0, delta=5.0)
            self.assertEqual(len(res["bursts"]), 1)

    def test_synthetic_square_440hz_with_silence_gap(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pcm = Path(tmp) / "square.raw"
            period = RATE // 440
            burst = [((8000 if (i % period) < period // 2 else -8000),) * 2 for i in range(4800)]
            silence = [(0, 0)] * 4800
            write_pcm(pcm, burst + silence + burst)
            proc = subprocess.run(
                [sys.executable, "-I", str(SCRIPT), str(pcm)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            res = json.loads(proc.stdout)
            self.assertEqual(len(res["bursts"]), 2)
            self.assertAlmostEqual(res["dominant_freq_hz"], 440.0, delta=5.0)

    def test_silence_fails_expect_freq_when_flagged(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pcm = Path(tmp) / "silence.raw"
            write_pcm(pcm, [(0, 0)] * 4800)
            proc = subprocess.run(
                [sys.executable, "-I", str(SCRIPT), str(pcm), "--expect-freq", "440", "--tol", "5"],
                capture_output=True, text=True,
            )
            self.assertNotEqual(proc.returncode, 0)


if __name__ == "__main__":
    unittest.main()
