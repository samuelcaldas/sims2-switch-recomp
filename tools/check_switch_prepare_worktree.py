"""Host tests for tools/prepare_worktree.py (TDD)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import prepare_worktree  # noqa: E402
SCRIPT = TOOLS / "prepare_worktree.py"


class PrepareWorktreeTest(unittest.TestCase):
    def test_seeds_missing_caches_and_skips_existing(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            src = tmp_path / "main"
            dst = tmp_path / "wt"
            (src / "build" / "switch" / "gen").mkdir(parents=True)
            (src / "build" / "switch" / "gen" / "a.o").write_bytes(b"OBJ_A")
            (src / "build" / "switch" / "gen-patched").mkdir(parents=True)
            (src / "build" / "switch" / "gen-patched" / "b.o").write_bytes(b"OBJ_B")

            # Pre-populate gen-patched in dst so it must NOT be overwritten
            (dst / "build" / "switch" / "gen-patched").mkdir(parents=True)
            (dst / "build" / "switch" / "gen-patched" / "b.o").write_bytes(b"KEEP_ME")

            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--main-root", str(src), "--worktree", str(dst), "--no-submodules"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual((dst / "build" / "switch" / "gen" / "a.o").read_bytes(), b"OBJ_A")
            self.assertEqual((dst / "build" / "switch" / "gen-patched" / "b.o").read_bytes(), b"KEEP_ME")
            self.assertIn("seeded: gen", proc.stdout)
            self.assertIn("skipped (exists): gen-patched", proc.stdout)


class IsolationTest(unittest.TestCase):
    def test_seeded_file_is_independent_of_the_main_cache(self):
        with tempfile.TemporaryDirectory() as base:
            main, tree = Path(base) / "main", Path(base) / "wt"
            source = main / "build" / "switch" / "gen" / "obj" / "a.o"
            source.parent.mkdir(parents=True)
            source.write_bytes(b"ORIGINAL")
            prepare_worktree.seed_caches(main, tree)
            seeded = tree / "build" / "switch" / "gen" / "obj" / "a.o"
            self.assertEqual(seeded.read_bytes(), b"ORIGINAL")
            with open(seeded, "r+b") as handle:  # a build rewriting an object in place
                handle.write(b"CORRUPTED")
            self.assertEqual(source.read_bytes(), b"ORIGINAL")

    def test_existing_empty_destination_is_filled_not_nested(self):
        with tempfile.TemporaryDirectory() as base:
            main, tree = Path(base) / "main", Path(base) / "wt"
            (main / "build" / "switch" / "gen").mkdir(parents=True)
            (main / "build" / "switch" / "gen" / "a.o").write_bytes(b"X")
            (tree / "build" / "switch" / "gen").mkdir(parents=True)
            prepare_worktree.seed_caches(main, tree)
            self.assertTrue((tree / "build" / "switch" / "gen" / "a.o").is_file())

    def test_existing_empty_nested_dir_tree_is_filled(self):
        with tempfile.TemporaryDirectory() as base:
            main, tree = Path(base) / "main", Path(base) / "wt"
            src_obj = main / "build" / "switch" / "gen" / "obj" / "a.o"
            src_obj.parent.mkdir(parents=True)
            src_obj.write_bytes(b"X")
            (tree / "build" / "switch" / "gen" / "obj").mkdir(parents=True)
            results = prepare_worktree.seed_caches(main, tree)
            self.assertIn("seeded: gen", results)
            self.assertTrue((tree / "build" / "switch" / "gen" / "obj" / "a.o").is_file())


if __name__ == "__main__":
    unittest.main()
