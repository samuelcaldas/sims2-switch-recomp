"""Report AArch64 .text size, largest functions, veneers, and 128 MiB branch headroom."""
import argparse
import json
import re
import sys
from pathlib import Path

BRANCH_REACH_BYTES = 128 * 1024 * 1024
MIB = 1024 * 1024
MIN_HEADROOM_MIB = -5.0  # regression guard, see ADR 0007

TEXT_HEADER_RE = re.compile(r"^\.text\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)")
FUNC_SECT_RE = re.compile(r"^\s+\.text\.([^\s]+)")
ADDR_SIZE_RE = re.compile(r"^\s+0x[0-9a-fA-F]+\s+(0x[0-9a-fA-F]+)\s+(.+)$")
VENEER_SYM_RE = re.compile(r"^\s+0x[0-9a-fA-F]+\s+(__\S+_veneer|\S*veneer\S*)$")


def parse_map(map_path, top_n=10):
    """Parse a GNU ld map file for .text size, veneers, and largest functions."""
    text_bytes = 0
    veneer_count = 0
    functions = []
    pending_func = None
    in_text = False

    with open(map_path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            header = TEXT_HEADER_RE.match(line)
            if header:
                text_bytes = int(header.group(1), 16)
                in_text = True
                continue
            if in_text and line.startswith(".") and not line.startswith(".text"):
                in_text = False
            if not in_text:
                continue
            if VENEER_SYM_RE.match(line):
                veneer_count += 1
                continue
            sect = FUNC_SECT_RE.match(line)
            if sect:
                pending_func = sect.group(1)
                continue
            if pending_func:
                addr_size = ADDR_SIZE_RE.match(line)
                if addr_size:
                    size = int(addr_size.group(1), 16)
                    functions.append({"name": pending_func, "size": size})
                pending_func = None

    functions.sort(key=lambda item: item["size"], reverse=True)
    headroom_bytes = BRANCH_REACH_BYTES - text_bytes
    return {
        "text_bytes": text_bytes,
        "text_mib": round(text_bytes / MIB, 2),
        "branch_reach_mib": round(BRANCH_REACH_BYTES / MIB, 2),
        "headroom_bytes": headroom_bytes,
        "headroom_mib": round(headroom_bytes / MIB, 2),
        "veneer_count": veneer_count,
        "largest_functions": functions[:top_n],
    }


def format_text(report):
    """Format the link report as human-readable text."""
    lines = [
        f".text: {report['text_bytes']} bytes ({report['text_mib']:.2f} MiB)",
        f"128 MiB boundary headroom: {report['headroom_mib']:.2f} MiB ({report['headroom_bytes']} bytes)",
        f"Veneer symbols: {report['veneer_count']}",
        "Largest functions:",
    ]
    for func in report["largest_functions"]:
        lines.append(f"  {func['size']:10d}  {func['name']}")
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map_file", type=Path, help="Path to GNU ld .map file")
    parser.add_argument("--top", type=int, default=10, help="Number of largest functions")
    parser.add_argument("--min-headroom-mib", type=float, default=MIN_HEADROOM_MIB,
                        help="Minimum allowed headroom in MiB")
    parser.add_argument("--json", action="store_true", help="Emit JSON output")
    args = parser.parse_args(argv)

    if not args.map_file.is_file():
        print(f"ERROR: map file not found: {args.map_file}", file=sys.stderr)
        return 2

    report = parse_map(args.map_file, top_n=args.top)
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(format_text(report))

    if report["headroom_mib"] < args.min_headroom_mib:
        print(
            f"FAIL: headroom {report['headroom_mib']:.2f} MiB < {args.min_headroom_mib:.2f} MiB",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
