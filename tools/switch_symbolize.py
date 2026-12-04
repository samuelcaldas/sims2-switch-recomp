"""Symbolize a SIMS2_SWITCH_STOP caller=+0x... offset against a GNU ld .map file."""
import argparse
import re
import sys
from pathlib import Path

SYM_RE = re.compile(r"^\s+(0x[0-9a-fA-F]+)\s+([A-Za-z_][A-Za-z0-9_]*)$")
CALLER_RE = re.compile(r"(?:caller=\+?)(0x[0-9a-fA-F]+)")


def load_symbols(map_path):
    """Return sorted list of (addr, name) from .text in map_path."""
    symbols = []
    in_text = False
    with open(map_path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if line.startswith(".text"):
                in_text = True
                continue
            if in_text and line.startswith(".") and not line.startswith(".text"):
                break
            if not in_text:
                continue
            match = SYM_RE.match(line)
            if match:
                symbols.append((int(match.group(1), 16), match.group(2)))
    symbols.sort(key=lambda item: item[0])
    return symbols


def resolve_offset(symbols, addr):
    """Return 'name+0xoffset' for addr, or 'unknown+0xaddr'."""
    best = None
    for sym_addr, name in symbols:
        if sym_addr <= addr:
            best = (sym_addr, name)
        else:
            break
    if best is None:
        return f"unknown+0x{addr:x}"
    return f"{best[1]}+0x{addr - best[0]:x}"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map_file", type=Path, help="Path to GNU ld .map file")
    parser.add_argument("target", help="Hex offset (0x...) or SIMS2_SWITCH_STOP line")
    args = parser.parse_args(argv)

    if not args.map_file.is_file():
        print(f"ERROR: map file not found: {args.map_file}", file=sys.stderr)
        return 2

    match = CALLER_RE.search(args.target)
    hex_str = match.group(1) if match else args.target.lstrip("+")
    try:
        addr = int(hex_str, 16)
    except ValueError:
        print(f"ERROR: invalid hex offset: {args.target}", file=sys.stderr)
        return 2

    symbols = load_symbols(args.map_file)
    print(resolve_offset(symbols, addr))
    return 0


if __name__ == "__main__":
    sys.exit(main())
