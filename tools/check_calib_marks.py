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


def synthetic(render=(14, 35, 1280, 720), fit=(300, 120, 1000, 650), size=(1280, 720), frame=True):
    """A screenshot: grey menu, the window at render, corner squares, magenta window frame, cyan fit frame."""
    rgb = np.full((size[1], size[0], 3), 32, np.uint8)
    left, top, right, bottom = render
    rgb[top:bottom, left:right] = (1, 35, 62)
    if frame:
        for name, (x, y) in {"tl": (left, top), "tr": (right - cm.MARK_SIZE, top), "bl": (left, bottom - cm.MARK_SIZE),
                             "br": (right - cm.MARK_SIZE, bottom - cm.MARK_SIZE)}.items():
            rgb[y:y + cm.MARK_SIZE, x:x + cm.MARK_SIZE] = cm.CORNER_COLORS[name]
        fl, ft, fr, fb = fit
        rgb[ft, fl:fr] = rgb[fb - 1, fl:fr] = cm.FIT_FRAME_COLOR
        rgb[ft:fb, fl] = rgb[ft:fb, fr - 1] = cm.FIT_FRAME_COLOR
    return rgb


class CalibMarksTest(unittest.TestCase):
    def test_render_area_is_the_outer_edge_of_the_corner_squares(self):
        box = cm.find_render_area(synthetic())
        self.assertEqual((box.left, box.top, box.right, box.bottom), (14, 35, 1280, 720))

    def test_fit_frame(self):
        box = cm.find_fit_frame(synthetic())
        self.assertEqual((box.left, box.top, box.right, box.bottom), (300, 120, 1000, 650))

    def test_panel_mapping_of_the_render_area_corners_and_centre(self):
        render = cm.find_render_area(synthetic())
        self.assertEqual(cm.to_panel(render, 14, 35), (0.0, 0.0))
        self.assertEqual(cm.to_panel(render, 1280, 720), (1280.0, 720.0))
        self.assertAlmostEqual(cm.to_panel(render, 647, 377.5)[0], 640.0)
        self.assertAlmostEqual(cm.to_panel(render, 647, 377.5)[1], 360.0)

    def test_game_point_goes_through_the_fit_frame(self):
        fit = cm.find_fit_frame(synthetic())
        self.assertEqual(cm.game_to_pixel(fit, 0, 0), (300.0, 120.0))
        self.assertEqual(cm.game_to_pixel(fit, 960, 540), (650.0, 385.0))

    def test_no_marks_is_an_error_not_a_guess(self):
        with self.assertRaises(cm.CalibrationError):
            cm.find_render_area(synthetic(frame=False))

    def test_tolerates_slight_colour_shift_and_a_one_pixel_blur(self):
        rgb = synthetic().astype(int) + 9
        self.assertEqual(cm.find_render_area(np.clip(rgb, 0, 255).astype(np.uint8)).width, 1266)

    def test_cli_on_a_png(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "shot.png"
            Image.fromarray(synthetic()).save(path)
            self.assertEqual(cm.main([str(path), "--pixel", "647", "377.5"]), 0)
            Image.fromarray(synthetic(frame=False)).save(path)
            self.assertEqual(cm.main([str(path)]), 1)


WIRING = (
    ("switch/launcher/ini_values.c", r'"calib_marks"', "ini key calib_marks"),
    ("switch/launcher/ini_parse.c", r"calib_marks = false", "default ini lists calib_marks = false"),
    ("switch/launcher/ini_parse.h", r"bool calib_marks;", "launcher_config field"),
    ("switch/launcher/apply_settings_libnx.c", r'set_integer\("S2_CALIB_MARKS",\s*config->calib_marks\)', "exports S2_CALIB_MARKS"),
    ("android/render/s2r_gles.c", r'#if VOID_PLATFORM_IS_SWITCH\n[^#]*draw_calib_marks[^#]*#endif', "draws marks inside a Switch-only block"),
    ("android/render/s2r_gles.c", r'getenv\("S2_CALIB_MARKS"\)', "reads S2_CALIB_MARKS"),
)


class WiringTest(unittest.TestCase):
    def test_wiring(self):
        for relative, pattern, message in WIRING:
            text = (ROOT / relative).read_text(encoding="utf-8")
            self.assertTrue(re.search(pattern, text, re.S), "%s: %s" % (relative, message))


if __name__ == "__main__":
    unittest.main()
