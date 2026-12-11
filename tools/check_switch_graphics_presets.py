#!/usr/bin/env python3
"""Check Switch graphics preset parity with Android's shipped Minimal Graphics set."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ANDROID_SETTINGS = ROOT / "android/host/sims2_settings.c"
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
    source = ANDROID_SETTINGS.read_text(encoding="utf-8")
    match = re.search(r"minimal_options\[\]\s*=\s*\{(.*?)\};", source, re.S)
    if not match:
        raise SystemExit("could not find Android minimal_options[]")
    actual = [(name, int(value)) for name, value in re.findall(r'\{\s*"([^"]+)"\s*,\s*(\d+)\s*\}', match.group(1))]
    if actual != MINIMAL:
        raise SystemExit("Android minimal_options[] differs from the Switch minimal preset: %r" % (actual,))


if __name__ == "__main__":
    check_minimal_matches_android()
    print("Switch graphics preset checks passed")
