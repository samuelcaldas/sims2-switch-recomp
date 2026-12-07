"""Checks tools/calib_marks.py on synthetic screenshots, and that the renderer and the launcher carry the marks."""
import re
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import calib_marks as cm  # noqa: E402


def synthetic(origin=(14, 36), scale=0.683, size=(1280, 720), ticks=True, corner=True):
    """A cropped screenshot: the window starts at origin, is drawn at scale pixels per window pixel and is cut by the screen."""
    rgb = np.full((size[1], size[0], 3), 32, np.uint8)
    ox, oy = origin
    rgb[oy:, ox:] = (1, 35, 62)
    if corner:
        side = max(2, round(cm.MARK_SIZE * scale))
        rgb[oy:oy + side, ox:ox + side] = cm.CORNER_COLORS["tl"]
    if ticks:
        thick = max(2, round(cm.TICK_WIDTH * scale))
        for k in range(1, 16):
            x = round(ox + k * cm.TICK_PITCH * scale)
            if x + thick < size[0]:
                rgb[oy:oy + round(cm.TICK_LENGTH * scale), x:x + thick] = cm.TICK_COLOR
        for k in range(1, 9):
            y = round(oy + k * cm.TICK_PITCH * scale)
            if y + thick < size[1]:
                rgb[y:y + thick, ox:ox + round(cm.TICK_LENGTH * scale)] = cm.TICK_COLOR
    return rgb


class CalibMarksTest(unittest.TestCase):
    def test_origin_is_the_top_left_square(self):
        calibration = cm.calibrate(synthetic())
        self.assertAlmostEqual(calibration.origin_x, 14, delta=0.6)
        self.assertAlmostEqual(calibration.origin_y, 36, delta=0.6)

    def test_scale_from_the_ticks_even_when_the_window_is_cropped(self):
        calibration = cm.calibrate(synthetic(scale=0.683))
        self.assertAlmostEqual(calibration.scale_x, 0.683, delta=0.003)
        self.assertAlmostEqual(calibration.scale_y, 0.683, delta=0.003)

    def test_another_scale(self):
        self.assertAlmostEqual(cm.calibrate(synthetic(scale=0.5)).scale_x, 0.5, delta=0.004)

    def test_game_point_to_panel_is_the_window_fraction(self):
        calibration = cm.calibrate(synthetic())
        fit = cm.Fit(0, 0, 1920, 1080)
        self.assertEqual(cm.game_to_panel(fit, 960, 540), (640.0, 360.0))
        self.assertEqual(cm.game_to_panel(fit, 0, 0), (0.0, 0.0))
        self.assertAlmostEqual(cm.game_to_panel(cm.Fit(240, 0, 1440, 1080), 960, 540)[0], 640.0)
        self.assertIs(type(calibration.origin_x), float)

    def test_pixel_to_panel_uses_origin_and_scale(self):
        calibration = cm.calibrate(synthetic(scale=0.683))
        panel_x, panel_y = cm.pixel_to_panel(calibration, 14 + 960 * 0.683, 36 + 540 * 0.683)
        self.assertAlmostEqual(panel_x, 640.0, delta=1.5)
        self.assertAlmostEqual(panel_y, 360.0, delta=1.5)

    def test_no_marks_is_an_error_not_a_guess(self):
        with self.assertRaises(cm.CalibrationError):
            cm.calibrate(synthetic(ticks=False, corner=False))
        with self.assertRaises(cm.CalibrationError):
            cm.calibrate(synthetic(ticks=False))

    def test_tolerates_slight_colour_shift(self):
        shifted = np.clip(synthetic().astype(int) + 9, 0, 255).astype(np.uint8)
        self.assertAlmostEqual(cm.calibrate(shifted).scale_x, 0.683, delta=0.004)

    def test_cli_on_a_png(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "shot.png"
            Image.fromarray(synthetic()).save(path)
            self.assertEqual(cm.main([str(path), "--game", "960", "540"]), 0)
            Image.fromarray(synthetic(ticks=False, corner=False)).save(path)
            self.assertEqual(cm.main([str(path)]), 1)


WIRING = (
    ("switch/launcher/ini_values.c", r'"calib_marks"', "ini key calib_marks"),
    ("switch/launcher/ini_parse.c", r"calib_marks = false", "default ini lists calib_marks = false"),
    ("switch/launcher/ini_parse.h", r"bool calib_marks;", "launcher_config field"),
    ("switch/launcher/apply_settings_libnx.c", r'set_integer\("S2_CALIB_MARKS",\s*config->calib_marks\)', "exports S2_CALIB_MARKS"),
    ("android/render/s2r_gles.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*draw_calib_marks[^#]*#endif', "draws marks inside a Switch-only block"),
    ("android/render/s2r_gles.c", r'getenv\("S2_CALIB_MARKS"\)', "reads S2_CALIB_MARKS"),
    ("android/render/s2r_gles.c", r'draw_calib_marks.*?TICK:', "draws the scale ticks"),
)


class WiringTest(unittest.TestCase):
    def test_wiring(self):
        for relative, pattern, message in WIRING:
            text = (ROOT / relative).read_text(encoding="utf-8")
            self.assertTrue(re.search(pattern, text, re.S), "%s: %s" % (relative, message))


if __name__ == "__main__":
    unittest.main()
