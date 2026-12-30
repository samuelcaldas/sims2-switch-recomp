#!/usr/bin/env python3
"""Check Switch graphics preset parity with Android's shipped Minimal Graphics set."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ANDROID_PRESET = ROOT / "android/host/graphics_preset.c"
PRESET_SOURCE = ROOT / "switch/launcher/gfx_presets.c"
MINIMAL = [
    ("MaterialDetail", 1), ("ObjectDetail", 2), ("Shadows", 1), ("EffectsQuality", 1),
    ("LightingQuality", 1), ("Reflection", 0), ("SnowOnGround", 0),
    ("EnableLotImpostersInLot", 0), ("EnableNeighborhoodOccupantsInLot", 0),
    ("LotSkirtSizeIncrease", 0), ("AnimationSamplingLevel", 1),
]


def check_minimal_matches_android():
    if not PRESET_SOURCE.is_file():
        raise SystemExit("Switch graphics preset module is missing: %s" % PRESET_SOURCE)
    source = ANDROID_PRESET.read_text(encoding="utf-8")
    match = re.search(r"minimum;\} options\[\]\s*=\s*\{(.*?)\};", source, re.S)
    if not match:
        raise SystemExit("could not find Android options[] in graphics_preset.c")
    actual = [(name, int(value)) for name, value in re.findall(r'\{\s*"([^"]+)"\s*,\s*(\d+)\s*\}', match.group(1))]
    if actual != MINIMAL:
        raise SystemExit("Android options[] differs from the Switch minimal preset: %r" % (actual,))


def function_body(source, signature):
    start = source.find(signature)
    if start < 0:
        raise SystemExit("missing function: %s" % signature)
    opening = source.find("{", start)
    depth = 0
    for index in range(opening, len(source)):
        depth += source[index] == "{"
        depth -= source[index] == "}"
        if depth == 0:
            return source[opening:index + 1]
    raise SystemExit("unterminated function: %s" % signature)


def require_markers(relative, markers):
    source = (ROOT / relative).read_text(encoding="utf-8")
    absent = [marker for marker in markers if marker not in source]
    if absent:
        raise SystemExit("%s lacks Switch graphics wiring: %s" % (relative, ", ".join(absent)))
    return source


def check_wiring():
    launcher = require_markers("switch/launcher/live_profile_libnx.c", (
        "switch_take_graphics_profile(struct gfx_request *request)", "gfx_option_manager_name",
        "gfx_values_any(&profiles[boot_mode].gfx)", "pending_graphics", "GFX_SOURCE_BOOT", "GFX_SOURCE_DOCK"))
    require_markers("switch/runtime/switch_hooks.h", ("../host/gfx_live.h", "switch_take_graphics_profile(struct gfx_request *request)"))
    require_markers("switch/launcher/apply_settings_libnx.c", (
        "PORT_OPTION_MINIMAL_GRAPHICS", "S2_GRAPHICS_LIVE", "S2_GRAPHICS_FLIP", "SIMS2_SWITCH_GFX note="))
    settings = require_markers("android/host/sims2_settings.c", (
        "switch_apply_graphics_profile", "gfx_live_tick", "gfx_live_request", "gfx_flip_due",
        "switch_request_graphics_flip", "MEM32(MEM32(p->manager) + 56)", "MEM32(MEM32(p->manager) + 52)",
        "0xA064C42Au", "0xA064CB41u", "s2_setting_internal_begin();", "s2_setting_internal_end();", "void_regs_save", "void_regs_load", "void_galloc(64)"))
    tick = function_body(settings, "void s2_fit_tick(void)")
    if tick.find("switch_apply_graphics_profile") < 0 or tick.find("switch_apply_graphics_profile") > tick.find("#line 410"):
        raise SystemExit("s2_fit_tick must apply graphics inside the Switch branch above #line 410")
    if "ui_fit_chooser || ui_fit_town_loading || ui_fit_option" not in function_body(settings, "static void switch_apply_graphics_profile(void)"):
        raise SystemExit("graphics apply must wait for chooser, town-loading or options readiness")
    if "launcher" not in launcher:
        raise SystemExit("unreachable")


if __name__ == "__main__":
    check_minimal_matches_android()
    check_wiring()
    print("Switch graphics preset checks passed")
