#!/usr/bin/env python3
"""Host behavioral test: changing 1 .c recompiles only it via ObjectBuilder cache."""
from __future__ import annotations

import ast
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_switch_runtime as bsr  # noqa: E402


class ObjectStalenessTest(unittest.TestCase):
    def test_changing_one_source_recompiles_only_that_source(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            orig_out, orig_root = bsr.OUT_DIR, bsr.REPO_ROOT
            bsr.OUT_DIR = tmp_path / "out"
            bsr.REPO_ROOT = tmp_path
            (bsr.OUT_DIR / "obj").mkdir(parents=True)
            (bsr.OUT_DIR / "cache").mkdir(parents=True)
            src_a = tmp_path / "a.c"
            src_b = tmp_path / "b.c"
            src_a.write_text("int a(void) { return 1; }\n", encoding="utf-8")
            src_b.write_text("int b(void) { return 2; }\n", encoding="utf-8")

            compiled: list[str] = []

            class FakeBuilder(bsr.ObjectBuilder):
                def compile(self, source, flags, key):
                    compiled.append(source.name)
                    obj = bsr.object_path(source)
                    obj.write_bytes(source.read_bytes())
                    return {"returncode": 0, "stdout": "", "stderr": ""}

            try:
                builder = FakeBuilder([], "gcc-test", "hdr")
                builder.build(src_a)
                builder.build(src_b)
                self.assertEqual(compiled, ["a.c", "b.c"])

                compiled.clear()
                src_a.write_text("int a(void) { return 42; }\n", encoding="utf-8")
                builder.build(src_a)
                builder.build(src_b)
                self.assertEqual(compiled, ["a.c"])
            finally:
                bsr.OUT_DIR, bsr.REPO_ROOT = orig_out, orig_root


class LinkBodyTest(unittest.TestCase):
    def test_link_refreshes_objects_then_runs_the_link(self) -> None:
        tree = ast.parse((ROOT / "tools" / "build_switch_runtime.py").read_text(encoding="utf-8"))
        link = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "link")
        called = [c.func.id for c in ast.walk(link) if isinstance(c, ast.Call) and isinstance(c.func, ast.Name)]
        self.assertEqual(called.count("refresh_stale_objects"), 1)
        self.assertIn("run_link", called)
        self.assertLess(called.index("refresh_stale_objects"), called.index("run_link"))


class LinkFailureTest(unittest.TestCase):
    def test_failed_link_with_an_old_nro_on_disk_is_a_failure(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            link_dir = Path(tmp)
            (link_dir / (bsr.LINK_TARGET + ".nro")).write_bytes(b"old nro from an earlier build")
            saved = (bsr.LINK_DIR, bsr.refresh_stale_objects, bsr.missing_link_objects, bsr.require_docker,
                     bsr.run_link, bsr.link_prefix)
            bsr.LINK_DIR = link_dir
            bsr.refresh_stale_objects = lambda *a: None
            bsr.missing_link_objects = lambda: ""
            bsr.require_docker = lambda *a: None
            bsr.link_prefix = lambda *a: []
            bsr.run_link = lambda *a: "exit 1\nno such service: toolchain\n"
            try:
                with self.assertRaises(SystemExit):
                    bsr.link("ctx", "img")
                self.assertFalse((link_dir / (bsr.LINK_TARGET + ".nro")).exists(), "stale nro must not survive")
            finally:
                (bsr.LINK_DIR, bsr.refresh_stale_objects, bsr.missing_link_objects, bsr.require_docker,
                 bsr.run_link, bsr.link_prefix) = saved


if __name__ == "__main__":
    unittest.main()
