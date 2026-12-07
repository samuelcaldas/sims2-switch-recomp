"""Exact touch points from an emulator screenshot, using the port's calibration marks.

With [debug] calib_marks = true the Switch renderer draws, on top of every frame (android/render/s2r_gles.c):
  - an 8x8 square in each corner of the WINDOW: top-left red, top-right green, bottom-left blue, bottom-right yellow;
  - a 1 px magenta frame on the window edge and a 1 px cyan frame on the edge of the FIT rectangle (the game picture).
The window is what the emulator stretches over its render area, so the corner squares give the panel (1280x720) exactly
and the cyan frame gives the game picture. From a screenshot this tool finds them and converts a point of the game
(1920x1080) or of the screenshot into the panel pixels an input script's touch triple needs.

  python3 tools/calib_marks.py SCREENSHOT.png                 # prints the calibration
  python3 tools/calib_marks.py SCREENSHOT.png --pixel 637 559 # screenshot pixel -> panel pixel
  python3 tools/calib_marks.py SCREENSHOT.png --game 960 540  # game point -> panel pixel
"""
import argparse
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image

PANEL_W, PANEL_H = 1280, 720
GAME_W, GAME_H = 1920, 1080
MARK_SIZE = 8
CORNER_COLORS = {"tl": (255, 0, 0), "tr": (0, 255, 0), "bl": (0, 0, 255), "br": (255, 255, 0)}
FIT_FRAME_COLOR = (0, 255, 255)
TOLERANCE = 40
MIN_PIXELS = 12


class CalibrationError(ValueError):
    """The screenshot does not show the marks (feature off, game not drawing yet, or colours altered)."""


@dataclass(frozen=True)
class Box:
    left: float
    top: float
    right: float
    bottom: float

    @property
    def width(self) -> float:
        return self.right - self.left

    @property
    def height(self) -> float:
        return self.bottom - self.top


def color_box(rgb: np.ndarray, color: tuple, region: Box = None) -> Box:
    """Bounding box (pixel edges, right/bottom exclusive) of the pixels within TOLERANCE of color."""
    near = np.all(np.abs(rgb.astype(int) - np.array(color)) <= TOLERANCE, axis=2)
    if region is not None:
        mask = np.zeros_like(near)
        mask[int(region.top):int(region.bottom), int(region.left):int(region.right)] = True
        near &= mask
    ys, xs = np.nonzero(near)
    if len(xs) < MIN_PIXELS:
        raise CalibrationError("mark %s not found (%d pixels)" % (color, len(xs)))
    return Box(float(xs.min()), float(ys.min()), float(xs.max() + 1), float(ys.max() + 1))


def find_render_area(rgb: np.ndarray) -> Box:
    """The window as it appears in the screenshot: the outer edges of the four corner squares."""
    height, width = rgb.shape[:2]
    quadrants = {"tl": Box(0, 0, width / 2, height / 2), "tr": Box(width / 2, 0, width, height / 2),
                 "bl": Box(0, height / 2, width / 2, height), "br": Box(width / 2, height / 2, width, height)}
    boxes = {name: color_box(rgb, CORNER_COLORS[name], quadrants[name]) for name in CORNER_COLORS}
    return Box(boxes["tl"].left, boxes["tl"].top, boxes["br"].right, boxes["br"].bottom)


def find_fit_frame(rgb: np.ndarray) -> Box:
    """The game picture (the fit rectangle) from the cyan frame."""
    return color_box(rgb, FIT_FRAME_COLOR)


def to_panel(render: Box, pixel_x: float, pixel_y: float) -> tuple:
    """Screenshot pixel -> panel pixel (the 1280x720 space of an input script touch)."""
    return ((pixel_x - render.left) * PANEL_W / render.width, (pixel_y - render.top) * PANEL_H / render.height)


def game_to_pixel(fit: Box, game_x: float, game_y: float) -> tuple:
    """Game point (1920x1080) -> screenshot pixel."""
    return (fit.left + game_x * fit.width / GAME_W, fit.top + game_y * fit.height / GAME_H)


def load_rgb(path: Path) -> np.ndarray:
    return np.asarray(Image.open(path).convert("RGB"))


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("screenshot", type=Path)
    parser.add_argument("--pixel", nargs=2, type=float, metavar=("X", "Y"))
    parser.add_argument("--game", nargs=2, type=float, metavar=("X", "Y"))
    args = parser.parse_args(argv)
    try:
        rgb = load_rgb(args.screenshot)
        render = find_render_area(rgb)
        fit = find_fit_frame(rgb)
    except (CalibrationError, OSError) as error:
        print("FAIL: %s" % error, file=sys.stderr)
        return 1
    print("render area (screenshot px): x %.1f..%.1f y %.1f..%.1f (%.1f x %.1f)" %
          (render.left, render.right, render.top, render.bottom, render.width, render.height))
    print("game picture (screenshot px): x %.1f..%.1f y %.1f..%.1f" % (fit.left, fit.right, fit.top, fit.bottom))
    if args.pixel:
        print("panel: %.1f %.1f" % to_panel(render, *args.pixel))
    if args.game:
        print("panel: %.1f %.1f" % to_panel(render, *game_to_pixel(fit, *args.game)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
