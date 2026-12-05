import os
from support import TempCase, unittest
from tq_errors import InvalidInput
from tq_paths import resolve_worktree
from tq_kinds import REGISTRY, normalize_args, build_invocation, wall_limit
from tq_config import Config


class WorktreeTest(TempCase):
    def test_main_and_dot_worktrees_are_accepted(self):
        (self.main / ".worktrees" / "a").mkdir(parents=True)
        self.assertEqual(resolve_worktree(self.main, str(self.main)), self.main)
        self.assertEqual(resolve_worktree(self.main, str(self.main / ".worktrees" / "a")),
                         self.main / ".worktrees" / "a")

    def test_outside_directory_is_rejected(self):
        with self.assertRaises(InvalidInput):
            resolve_worktree(self.main, str(self.base))

    def test_symlink_escape_is_rejected(self):
        (self.main / ".worktrees").mkdir()
        os.symlink(self.base, self.main / ".worktrees" / "evil")
        with self.assertRaises(InvalidInput):
            resolve_worktree(self.main, str(self.main / ".worktrees" / "evil"))

    def test_dotdot_escape_is_rejected(self):
        with self.assertRaises(InvalidInput):
            resolve_worktree(self.main, str(self.main / ".worktrees" / ".." / ".."))


class KindTest(TempCase):
    def config(self, **values):
        return Config({"keys": {"default": str(self.base)}, "sdmc": {"a": str(self.base)},
                       "zip": {"z": str(self.base / "z.zip")}, **values})

    def test_allowlist_only(self):
        with self.assertRaises(InvalidInput):
            normalize_args("shell", {}, self.main, self.config())

    def test_check_script_name_is_strict(self):
        for bad in ("../check_x.py", "check_x.py;ls", "evil.py", "check_missing.py", "tools/check_ok.py"):
            with self.assertRaises(InvalidInput, msg=bad):
                normalize_args("check", {"script": bad}, self.main, self.config())

    def test_unknown_argument_rejected(self):
        with self.assertRaises(InvalidInput):
            normalize_args("check", {"script": "check_ok.py", "x": "1"}, self.main, self.config())

    def test_check_argv_is_a_fixed_list_without_shell(self):
        args = normalize_args("check", {"script": "check_ok.py"}, self.main, self.config())
        invocation = build_invocation("check", args, self.main, self.config(), "ctx")
        self.assertIsInstance(invocation.argv, list)
        self.assertTrue(invocation.argv[1].endswith("tools/check_ok.py"))

    def test_registry_resource_classes(self):
        self.assertEqual(REGISTRY["check"].resource, "light")
        self.assertEqual(REGISTRY["build_nro"].resource, "heavy")
        self.assertEqual(REGISTRY["emulator"].resource, "emulator")
        self.assertEqual(set(REGISTRY), {"check", "check_all", "build_nro", "build_generated",
                                         "build_runtime", "emulator", "docs_check"})

    def test_build_output_must_stay_under_build(self):
        with self.assertRaises(InvalidInput):
            normalize_args("build_nro", {"source": "src", "target": "t", "output": "../x"},
                           self.main, self.config())
        args = normalize_args("build_nro", {"source": "src", "target": "t", "output": "build/switch"},
                              self.main, self.config())
        self.assertEqual(args["output"], "build/switch")

    def test_runtime_compile_requires_clean_report_and_no_nro_artifact(self):
        tools = self.main / "tools"
        tools.mkdir(parents=True, exist_ok=True)
        (tools / "build_switch_runtime.py").write_text("", encoding="utf-8")
        args = normalize_args("build_runtime", {"target": "compile"}, self.main, self.config())
        invocation = build_invocation("build_runtime", args, self.main, self.config(), "ctx")
        self.assertEqual(invocation.argv[-2:], ["--compile-only", "--require-clean"])
        self.assertNotIn("nro", invocation.extra)

    def test_emulator_unknown_alias_rejected_and_defaults_applied(self):
        (self.main / "build" / "x").mkdir(parents=True)
        (self.main / "build" / "x" / "a.nro").write_bytes(b"nro")
        with self.assertRaises(InvalidInput):
            normalize_args("emulator", {"nro": "build/x/a.nro", "sdmc": "nope"}, self.main, self.config())
        args = normalize_args("emulator", {"nro": "build/x/a.nro", "sdmc": "a"}, self.main, self.config())
        self.assertEqual(args["marker"], "SIMS2_SWITCH_BOOT_OK")
        self.assertEqual(args["timeout"], 900)

    def test_emulator_nro_must_be_under_worktree(self):
        (self.base / "evil.nro").write_bytes(b"x")
        with self.assertRaises(InvalidInput):
            normalize_args("emulator", {"nro": str(self.base / "evil.nro")}, self.main, self.config())

    def test_emulator_hold_is_forwarded_and_extends_wall_limit(self):
        (self.main / "build").mkdir(exist_ok=True)
        (self.main / "build" / "a.nro").write_bytes(b"nro")
        tools = self.main / "tools"
        tools.mkdir(exist_ok=True)
        (tools / "run_switch_emulator.py").write_text("")
        normal = normalize_args("emulator", {"nro": "build/a.nro"}, self.main, self.config())
        args = normalize_args("emulator", {"nro": "build/a.nro", "hold_after_marker": "30"}, self.main, self.config())
        invocation = build_invocation("emulator", args, self.main, self.config(), "ctx")
        self.assertEqual(normal["hold_after_marker"], 0)
        self.assertEqual(invocation.argv[invocation.argv.index("--hold-after-marker") + 1], "30")
        self.assertEqual(wall_limit("emulator", args), wall_limit("emulator", normal) + 30)

    def test_bad_integer_and_bool(self):
        with self.assertRaises(InvalidInput):
            normalize_args("build_generated", {"jobs": "zero"}, self.main, self.config())
        with self.assertRaises(InvalidInput):
            normalize_args("check_all", {"require_all": "maybe"}, self.main, self.config())


if __name__ == "__main__":
    unittest.main()
