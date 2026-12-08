#!/usr/bin/env python3
"""List file handles that are still used after the game renames the file they were opened on.

Purpose:
    On Windows a handle follows its file through a rename. The Switch port can close an idle `.package`
    descriptor (the handle cap, `android/host/files.c`) and reopen it later by its old path. After a rename,
    that path names a different file, or no file. This script reads an `iotrace.log` from the console and reports,
    for every rename (`N` line), the handles opened on the source or destination path that are used after the rename.
    A lazy reopen (`M` line) after the rename is the case to look at first.

Inputs:
    iotrace        path to an iotrace.log (letters: O open, M lazy host open, R read, W write, C cached read,
                   S seek/size, E end of file, N rename; see android/host/files.c)
    --out PATH     report file (default: tmp/iotrace_rename_handles/<folder of the iotrace>.txt under the repo root,
                   for example 20261208-184150.txt, so each console run keeps its own report)
    --max N        uses listed per handle (default 5)

Environment: none.

Output:
    A text report at --out; the script prints its path. Exit 0 always (it reports, it does not judge).

Example:
    python3 tools/iotrace_rename_handles.py tmp/switch-logs-after-run/20261208-184150/iotrace.log
"""
import argparse
import pathlib
import sys

USE_LETTERS = {"R", "W", "C", "S", "E", "M"}


def normalise(path):
    """Windows-style key for a guest path: forward slashes, lower case."""
    return path.strip().replace("\\", "/").lower()


def parse_rename(rest):
    """Split the text after `N <a> <b> ` into (source, destination), or None."""
    if " -> " not in rest:
        return None
    source, destination = rest.split(" -> ", 1)
    return source.strip(), destination.strip()


def read_trace(trace_path):
    """Return (opens, renames, uses).

    opens:   handle -> list of (line, guest path), in trace order
    renames: list of (line, source, destination)
    uses:    handle -> list of (line, letter, text)
    """
    opens, renames, uses = {}, [], {}
    with open(trace_path, encoding="utf-8", errors="replace") as trace:
        for number, raw in enumerate(trace, 1):
            line = raw.rstrip("\n")
            parts = line.split(" ", 5)
            if not parts or not parts[0]:
                continue
            letter = parts[0]
            if letter == "O" and len(parts) >= 6 and parts[1] != "FFFFFFFF":
                opens.setdefault(parts[1], []).append((number, parts[5]))
            elif letter == "N" and len(parts) >= 4:
                pair = parse_rename(line.split(" ", 3)[3])
                if pair:
                    renames.append((number, pair[0], pair[1]))
            elif letter in USE_LETTERS and len(parts) >= 2:
                uses.setdefault(parts[1], []).append((number, letter, line))
    return opens, renames, uses


def open_path_at(opens, handle, line):
    """Guest path the handle was last opened on before `line`, or None."""
    path = None
    for number, guest in opens.get(handle, []):
        if number > line:
            break
        path = guest
    return path


def handles_on(opens, key, before):
    """Handles whose most recent open before `before` was on the path `key`."""
    found = []
    for handle in opens:
        path = open_path_at(opens, handle, before)
        if path is not None and normalise(path) == key:
            found.append(handle)
    return found


def next_open_line(opens, handle, after):
    """First line after `after` where this handle number is opened again, or None."""
    for number, _ in opens.get(handle, []):
        if number > after:
            return number
    return None


def report_rename(out, opens, uses, rename, max_uses):
    """Write the handles of one rename; return how many lazy reopens followed it."""
    number, source, destination = rename
    out.write(f"N line {number}: {source} -> {destination}\n")
    reopens = 0
    for role, key in (("source", normalise(source)), ("destination", normalise(destination))):
        for handle in sorted(handles_on(opens, key, number)):
            limit = next_open_line(opens, handle, number)
            after = [u for u in uses.get(handle, []) if u[0] > number and (limit is None or u[0] < limit)]
            if not after:
                continue
            lazy = [u for u in after if u[1] == "M"]
            reopens += len(lazy)
            out.write(f"  {role} handle {handle}: {len(after)} uses after the rename, {len(lazy)} lazy reopens\n")
            for used in after[:max_uses]:
                out.write(f"    line {used[0]}: {used[2][:200]}\n")
    return reopens


def default_out(trace):
    """tmp/iotrace_rename_handles/<folder of the iotrace>.txt under the repo root (deterministic per input)."""
    root = pathlib.Path(__file__).resolve().parent.parent
    name = trace.resolve().parent.name or trace.stem
    return root / "tmp" / "iotrace_rename_handles" / f"{name}.txt"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("iotrace")
    parser.add_argument("--out")
    parser.add_argument("--max", type=int, default=5)
    args = parser.parse_args()
    trace = pathlib.Path(args.iotrace)
    if not trace.is_file():
        sys.exit(f"no such iotrace: {trace}")
    opens, renames, uses = read_trace(trace)
    out_path = pathlib.Path(args.out) if args.out else default_out(trace)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    total_reopens = 0
    with open(out_path, "w", encoding="utf-8") as out:
        out.write(f"iotrace: {trace}\nrenames: {len(renames)}\n\n")
        for rename in renames:
            total_reopens += report_rename(out, opens, uses, rename, args.max)
        out.write(f"\nlazy reopens after a rename, all handles: {total_reopens}\n")
    print(out_path)


if __name__ == "__main__":
    main()
