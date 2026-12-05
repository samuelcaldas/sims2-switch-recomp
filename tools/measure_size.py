#!/usr/bin/env python3
"""Measure top 10 oversized modules (>=200L) and functions (>15L) in tools/*.py."""
from __future__ import annotations

import ast
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def _long_functions(src: str, filename: str) -> list[tuple[int, str]]:
    try:
        tree = ast.parse(src)
    except SyntaxError:
        return []
    fns: list[tuple[int, str]] = []
    for node in ast.walk(tree):
        if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)):
            flen = getattr(node, "end_lineno", node.lineno) - node.lineno + 1
            if flen > 15:
                fns.append((flen, f"{filename}:{node.name}"))
    return fns


def measure(tools_dir: Path) -> dict[str, list[dict[str, object]]]:
    mods: list[tuple[int, str]] = []
    fns: list[tuple[int, str]] = []
    for p in sorted(tools_dir.glob("*.py")):
        src = p.read_text(encoding="utf-8", errors="replace")
        n_lines = len(src.splitlines())
        if n_lines >= 200:
            mods.append((n_lines, p.name))
        fns.extend(_long_functions(src, p.name))
    mods.sort(reverse=True)
    fns.sort(reverse=True)
    return {"top_modules": [{"name": n, "lines": l} for l, n in mods[:10]],
            "top_functions": [{"name": n, "lines": l} for l, n in fns[:10]]}


def main() -> int:
    print(json.dumps(measure(ROOT / "tools"), indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
