"""Write the synthetic touch/pad/stick fixture to a dedicated emulator SD tree."""
import argparse
from pathlib import Path


def write_fixture(root):
    path = root / "switch" / "sims2" / "input.txt"
    path.parent.mkdir(parents=True, exist_ok=True)
    rows = ["0 0 0 0 0 0 0 1 640 360"]
    rows.extend(f"{frame} 0 0 0 0 0 0" for frame in range(1, 72))
    rows += ["72 1 0 32767 0 0 0", "73 1 0x8 32767 0 0 32767", "74 1 0 32767 0 0 32767"]
    rows.extend(f"{frame} 1 0 0 0 0 0" for frame in range(75, 90))
    with path.open("x", encoding="ascii") as fixture:
        fixture.write("\n".join(rows) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdmc", type=Path)
    write_fixture(parser.parse_args().sdmc)
