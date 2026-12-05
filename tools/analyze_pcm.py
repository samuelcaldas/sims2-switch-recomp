#!/usr/bin/env python3
"""Analyze s16le stereo 48 kHz PCM captures (frames, bursts, amplitude, L==R, dominant frequency)."""
from __future__ import annotations

import argparse
import json
import math
import struct
import sys
from pathlib import Path

DEFAULT_RATE = 48000


def goertzel_power(samples: list[int], rate: int, freq: float) -> float:
    k = (len(samples) * freq) / rate
    omega = (2.0 * math.pi * k) / len(samples)
    coeff = 2.0 * math.cos(omega)
    q1 = 0.0
    q2 = 0.0
    for s in samples:
        q0 = coeff * q1 - q2 + s
        q2 = q1
        q1 = q0
    return q1 * q1 + q2 * q2 - q1 * q2 * coeff


def find_dominant_freq(samples: list[int], rate: int) -> float | None:
    if len(samples) < 64:
        return None
    chunk = samples[: min(len(samples), 4096)]
    best_freq = 0.0
    best_pow = -1.0
    for f in range(50, 2001, 5):
        p = goertzel_power(chunk, rate, float(f))
        if p > best_pow:
            best_pow = p
            best_freq = float(f)
    for step in (1.0, 0.25):
        lo = max(20.0, best_freq - 5.0 * step)
        hi = best_freq + 5.0 * step
        f = lo
        while f <= hi:
            p = goertzel_power(chunk, rate, f)
            if p > best_pow:
                best_pow = p
                best_freq = f
            f += step
    return round(best_freq, 2)


def find_bursts(left: list[int], rate: int, gap_frames: int = 480) -> list[dict[str, float]]:
    bursts: list[dict[str, float]] = []
    in_burst = False
    start = 0
    zero_run = 0
    last_nz = 0
    for i, v in enumerate(left):
        if v != 0:
            if not in_burst:
                in_burst = True
                start = i
            zero_run = 0
            last_nz = i
        elif in_burst:
            zero_run += 1
            if zero_run >= gap_frames:
                bursts.append({"start_s": round(start / rate, 4), "end_s": round(last_nz / rate, 4)})
                in_burst = False
    if in_burst:
        bursts.append({"start_s": round(start / rate, 4), "end_s": round(last_nz / rate, 4)})
    return bursts


def analyze(path: Path, rate: int) -> dict[str, object]:
    raw = path.read_bytes()
    usable = len(raw) - (len(raw) % 4)
    pairs = list(struct.iter_unpack("<hh", raw[:usable]))
    frames = len(pairs)
    left = [p[0] for p in pairs]
    right = [p[1] for p in pairs]
    nz_left = [v for v in left if v != 0]
    nz_frames = sum(1 for l, r in pairs if l != 0 or r != 0)
    max_amp = max((max(abs(l), abs(r)) for l, r in pairs), default=0)
    lr_same = all(l == r for l, r in pairs)
    bursts = find_bursts(left, rate)
    dom_freq = find_dominant_freq(nz_left, rate)
    return {
        "frames": frames,
        "duration_s": round(frames / rate, 4),
        "nonzero_pct": round((100.0 * nz_frames / frames) if frames else 0.0, 2),
        "max_amplitude": max_amp,
        "lr_identical": lr_same,
        "bursts": bursts,
        "dominant_freq_hz": dom_freq,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pcm", type=Path, help="Path to s16le stereo PCM file")
    parser.add_argument("--rate", type=int, default=DEFAULT_RATE)
    parser.add_argument("--expect-freq", type=float, default=None)
    parser.add_argument("--tol", type=float, default=5.0)
    args = parser.parse_args(argv)

    res = analyze(args.pcm, args.rate)
    print(json.dumps(res, indent=2))
    if args.expect_freq is not None:
        dom = res["dominant_freq_hz"]
        if dom is None or abs(float(dom) - args.expect_freq) > args.tol:
            print(f"FAIL: dominant_freq_hz={dom} outside {args.expect_freq}+/-{args.tol}", file=sys.stderr)
            return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
