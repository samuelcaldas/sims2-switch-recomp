"""E4 static wiring check: [debug] async_link reaches the renderer, and the Switch linkers are surfaceless.

The launcher exports S2_ASYNC_LINK, the compat __system_property_get turns it into debug.s2.asynclink, and the
renderer (switch-mesa has no pbuffer config) makes its link contexts surfaceless. Default stays off.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHECKS = (
    ("switch/launcher/apply_settings_libnx.c", r'set_integer\("S2_ASYNC_LINK",\s*config->async_link\)', "launcher must export S2_ASYNC_LINK"),
    ("switch/launcher/ini_parse.c", r"async_link = false", "the default ini must list async_link = false"),
    ("switch/compat/compat_process.c", r'getenv\("S2_ASYNC_LINK"\)', "the property seam must read S2_ASYNC_LINK"),
    ("android/render/s2r_gles.c", r"glGetShaderSource\(probe[^;]*;[^}]*linker_probe_source", "the render thread must compare the linker probe's source text, not only its id (names collide between unshared contexts)"),
    ("android/render/s2r_gles.c", r"if \(L\.surface\[i\] != EGL_NO_SURFACE\) eglDestroySurface", "linkers_stop must not destroy the EGL_NO_SURFACE of a surfaceless linker"),
    ("android/render/s2r_gles.c", r'#if VOID_PLATFORM_IS_SWITCH\n\s*/\* switch-mesa.s config is window-only.*?EGL_KHR_surfaceless_context', "Switch linkers must check EGL_KHR_surfaceless_context"),
)


def main() -> int:
    for relative, pattern, message in CHECKS:
        text = (ROOT / relative).read_text(encoding="utf-8")
        if not re.search(pattern, text, re.S):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    print("OK: async_link wiring")
    return 0


if __name__ == "__main__":
    sys.exit(main())
