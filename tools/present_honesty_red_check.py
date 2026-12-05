#!/usr/bin/env python3
"""RED host check for present honesty: s2r_core.c must gate void_android_frame_presented on swap success."""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
S2R_CORE = ROOT / "android" / "render" / "s2r_core.c"


def main() -> int:
    text = S2R_CORE.read_text(encoding="utf-8")
    start = text.index("void s2r_present(")
    end = text.index("\n}", start) + 2
    body = text[start:end]
    if "SIMS2_SWITCH_PRESENT_FAIL" not in text and "void_android_frame_present_failed" not in text:
        print("RED: android/render/s2r_core.c calls void_android_frame_presented() unconditionally without checking be->present() / SIMS2_SWITCH_PRESENT_FAIL")
        return 1
    if "if (void_android_frame_presented) void_android_frame_presented();" in body:
        print("RED: s2r_present still invokes void_android_frame_presented() without gating on swap result")
        return 1
    print("PASS: s2r_present gates frame_presented on swap result")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
