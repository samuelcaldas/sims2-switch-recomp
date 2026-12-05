"""Write the synthetic touch/pad/stick fixture to a dedicated emulator SD tree."""
import argparse
from pathlib import Path


def write_fixture(root):
    root.mkdir(parents=True, exist_ok=True)
    path = root / "input.txt"
    rows = ["text=scripted-answer", "0 0 0 0 0 0 0 1 640 360"]
    rows.extend(f"{frame} 0 0 0 0 0 0" for frame in range(1, 72))
    rows += ["72 1 0 32767 0 0 0", "73 1 0x8 32767 0 0 32767", "74 1 0 32767 0 0 32767"]
    rows.extend(f"{frame} 1 0 0 0 0 0" for frame in range(75, 90))
    with path.open("x", encoding="ascii") as fixture:
        fixture.write("\n".join(rows) + "\n")
    config = root / "sims2.ini"
    with config.open("x", encoding="ascii") as fixture:
        fixture.write("[game]\nedition = EP9\nlanguage = system\ndata = zip\n\n")
        fixture.write("[handheld]\ntouch = true\nui_scale = 100\nfps_limit = 30\n\n")
        fixture.write("[docked]\npointer = sticks\npointer_accel = 1.0\nui_scale = 100\nfps_limit = 60\n\n")
        fixture.write("[debug]\nlog = true\ninput_script = true\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdmc", type=Path)
    write_fixture(parser.parse_args().sdmc)
