"""E5 static wiring check: [debug] frame_profile reaches the port's own slow-frame log on Switch.

The Switch data folder is always "userdata", so the Android "userdata-qa-*" convention cannot switch on the
[s2r-frame] breakdown there. The launcher exports S2_FRAME_PROFILE and s2r_present.c reads it on Switch only.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHECKS = (
    ("switch/launcher/apply_settings_libnx.c", r'set_integer\("S2_FRAME_PROFILE",\s*config->frame_profile\)', "launcher must export S2_FRAME_PROFILE"),
    ("switch/launcher/ini_parse.c", r"frame_profile = false", "the default ini must list frame_profile = false"),
    ("android/render/s2r_gles.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*\[s2r-gl-time\][^#]*#endif', "s2r_gles.c must log its wall time per frame ([s2r-gl-time]) inside a Switch-only block"),
    ("android/render/s2r_gles.c", r"static void gl_draw_body\(", "gl_draw must be timed through a Switch-only wrapper around gl_draw_body"),
    ("android/render/s2r_present.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*getenv\("S2_FRAME_PROFILE"\)[^#]*#endif', "s2r_present.c must read S2_FRAME_PROFILE inside a Switch-only block"),
)


def main() -> int:
    for relative, pattern, message in CHECKS:
        if not re.search(pattern, (ROOT / relative).read_text(encoding="utf-8"), re.S):
            print("FAIL: %s: %s" % (relative, message))
            return 1
    print("OK: frame_profile wiring")
    return 0


if __name__ == "__main__":
    sys.exit(main())
