"""Exact touch points from an emulator screenshot, using the port's calibration marks.

The emulator window can be bigger than the screenshot (Xvfb 1280x720 cuts it), so the corners are not enough. With
[debug] calib_marks = true the Switch renderer draws, on every frame (android/render/s2r_gles.c):
  - an 8x8 red square in the window's top-left corner (the origin) and 8x8 squares green/blue/yellow in the others;
  - orange ticks (4 px wide, 24 px long) every 120 window pixels along the top edge and the left edge: their spacing
    in the screenshot is the scale, whatever part of the window the screenshot shows;
  - a 1 px magenta frame on the window edge and a 1 px cyan frame on the fit rectangle (the game picture).
From a screenshot this tool gets origin and scale and converts a game point (1920x1080) into the 1280x720 panel pixels
an input script's touch triple uses (the panel is the window: panel = window pixel * 1280 / window width).

  python3 tools/calib_marks.py SCREENSHOT.png                    # prints the calibration
  python3 tools/calib_marks.py SCREENSHOT.png --game 960 540     # game point -> panel pixel (fit = whole window)
  python3 tools/calib_marks.py SCREENSHOT.png --game 960 540 --fit 240 0 1440 1080   # fit rectangle from the log
  python3 tools/calib_marks.py SCREENSHOT.png --pixel 637 559    # screenshot pixel -> panel pixel
"""
import argparse
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image

PANEL_W, PANEL_H = 1280, 720
GAME_W, GAME_H = 1920, 1080
WINDOW_W, WINDOW_H = 1920, 1080
MARK_SIZE = 8
TICK_PITCH, TICK_WIDTH, TICK_LENGTH = 120, 4, 24
CORNER_COLORS = {"tl": (255, 0, 0), "tr": (0, 255, 0), "bl": (0, 0, 255), "br": (255, 255, 0)}
TICK_COLOR = (255, 128, 0)
TOLERANCE = 40
MIN_PIXELS = 4


class CalibrationError(ValueError):
    """The screenshot does not show the marks (feature off, game not drawing yet, or colours altered)."""


@dataclass(frozen=True)
class Calibration:
    origin_x: float
    origin_y: float
    scale_x: float
    scale_y: float


@dataclass(frozen=True)
class Fit:
    left: float
    top: float
    width: float
    height: float


def near(rgb: np.ndarray, color: tuple) -> np.ndarray:
    return np.all(np.abs(rgb.astype(int) - np.array(color)) <= TOLERANCE, axis=2)


def runs(flags: np.ndarray) -> list:
    """Centres (pixel edges convention: pixel i spans i..i+1) of the runs of True in a 1-D mask."""
    centres, start = [], None
    for index, flag in enumerate(list(flags) + [False]):
        if flag and start is None:
            start = index
        if not flag and start is not None:
            centres.append((start + index) / 2.0)
            start = None
    return centres


def find_origin(rgb: np.ndarray) -> tuple:
    """Top-left corner of the red square: the window's origin in the screenshot."""
    ys, xs = np.nonzero(near(rgb, CORNER_COLORS["tl"]))
    if len(xs) < MIN_PIXELS:
        raise CalibrationError("origin mark (red square) not found (%d pixels)" % len(xs))
    return float(xs.min()), float(ys.min())


def fit_line(centres: list, what: str) -> float:
    """Pixels per window pixel from tick centres: slope of centre against k * TICK_PITCH (k = 1, 2, ...)."""
    if len(centres) < 3:
        raise CalibrationError("%s: %d ticks found, need at least 3" % (what, len(centres)))
    indices = np.arange(1, len(centres) + 1) * TICK_PITCH
    slope = np.polyfit(indices, np.array(centres), 1)[0]
    return float(slope)


def calibrate(rgb: np.ndarray) -> Calibration:
    """Origin from the red square, scale from the orange ticks along the top and the left edge."""
    origin_x, origin_y = find_origin(rgb)
    mask = near(rgb, TICK_COLOR)
    band_h = max(2, int(TICK_LENGTH * 0.4))
    top = runs(mask[int(origin_y) + 1:int(origin_y) + 1 + band_h, int(origin_x) + 3:].any(axis=0))
    left = runs(mask[int(origin_y) + 3:, int(origin_x) + 1:int(origin_x) + 1 + band_h].any(axis=1))
    scale_x = fit_line(top, "top ticks")
    scale_y = fit_line(left, "left ticks")
    return Calibration(origin_x, origin_y, scale_x, scale_y)


def pixel_to_panel(calibration: Calibration, pixel_x: float, pixel_y: float) -> tuple:
    """Screenshot pixel -> panel pixel (the 1280x720 space of an input script touch)."""
    window_x = (pixel_x - calibration.origin_x) / calibration.scale_x
    window_y = (pixel_y - calibration.origin_y) / calibration.scale_y
    return (window_x * PANEL_W / WINDOW_W, window_y * PANEL_H / WINDOW_H)


def game_to_panel(fit: Fit, game_x: float, game_y: float) -> tuple:
    """Game point (1920x1080) -> panel pixel, through the fit rectangle (window pixels, top-left origin)."""
    window_x = fit.left + game_x * fit.width / GAME_W
    window_y = fit.top + game_y * fit.height / GAME_H
    return (window_x * PANEL_W / WINDOW_W, window_y * PANEL_H / WINDOW_H)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("screenshot", type=Path)
    parser.add_argument("--pixel", nargs=2, type=float, metavar=("X", "Y"))
    parser.add_argument("--game", nargs=2, type=float, metavar=("X", "Y"))
    parser.add_argument("--fit", nargs=4, type=float, metavar=("X", "Y", "W", "H"), default=(0, 0, WINDOW_W, WINDOW_H))
    args = parser.parse_args(argv)
    try:
        calibration = calibrate(np.asarray(Image.open(args.screenshot).convert("RGB")))
    except (CalibrationError, OSError) as error:
        print("FAIL: %s" % error, file=sys.stderr)
        return 1
    print("window origin in the screenshot: %.1f, %.1f; scale %.4f x %.4f screenshot px per window px (window %dx%d)" % (
        calibration.origin_x, calibration.origin_y, calibration.scale_x, calibration.scale_y, WINDOW_W, WINDOW_H))
    print("window size on screen: %.0f x %.0f px" % (calibration.scale_x * WINDOW_W, calibration.scale_y * WINDOW_H))
    if args.pixel:
        print("panel: %.1f %.1f" % pixel_to_panel(calibration, *args.pixel))
    if args.game:
        print("panel: %.1f %.1f" % game_to_panel(Fit(*args.fit), *args.game))
    return 0


if __name__ == "__main__":
    sys.exit(main())
