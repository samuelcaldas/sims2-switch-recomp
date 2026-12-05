#!/usr/bin/env python3
"""Ensure GLES uses the platform window size when EGL cannot report surface dimensions."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = (root / "android/render/s2r_gles.c").read_text()
query = source.index("eglQuerySurface(G.display, surface, EGL_WIDTH, &sw);")
height_query = source.index("eglQuerySurface(G.display, surface, EGL_HEIGHT, &sh);", query)
next_render_step = source.index("gl_tex *bb =", height_query)
segment = source[query:next_render_step]
assert "if (sw <= 0 || sh <= 0)" in segment, "missing fallback for unavailable EGL surface dimensions"
assert "void_android_screen_size(&sw, &sh);" in segment, "Switch window-size seam must supply the fallback dimensions"
assert segment.index("if (sw <= 0 || sh <= 0)") < segment.index("void_android_screen_size(&sw, &sh);"), "fallback must follow EGL queries"
print("PASS: GLES falls back to platform window dimensions when EGL reports zero")
