import tomllib

from support import TempCase, unittest
from tq_errors import InvalidInput
from tq_install import BEGIN_MARKER, END_MARKER, install_local

CLAUDE_FILES = {".claude/skills/test-queue/SKILL.md", ".claude/agents/test-queue.md", "CLAUDE.md"}
CODEX_FILES = {".agents/skills/test-queue/SKILL.md", ".agents/skills/test-queue/agents/openai.yaml",
               ".codex/agents/test-queue.toml", "AGENTS.md"}
AGY_FILES = {".agents/skills/test-queue/SKILL.md", ".agents/agents/test-queue.md", "AGENTS.md", "GEMINI.md"}
CLAUDE_ONLY_WORDS = ("Monitor", "run_in_background", "Bash(", "allowed-tools", "subagent_type")


def frontmatter(text):
    head = text.split("---\n")[1]
    return {line.split(":", 1)[0]: line.split(":", 1)[1].strip() for line in head.splitlines()
            if line and not line.startswith((" ", "#"))}


class InstallCliTest(TempCase):
    def read(self, name):
        return (self.main / name).read_text()

    def test_each_cli_writes_only_its_files(self):
        for cli, expected in (("claude", CLAUDE_FILES), ("codex", CODEX_FILES), ("agy", AGY_FILES)):
            (self.base / cli).mkdir()
            report = install_local(self.base / cli, cli=cli)
            self.assertEqual(set(report), expected, cli)
            self.assertTrue(all((self.base / cli / name).is_file() for name in expected))

    def test_all_is_the_union_without_duplicates_and_idempotent(self):
        first = install_local(self.main)
        self.assertEqual(set(first), CLAUDE_FILES | CODEX_FILES | AGY_FILES)
        self.assertTrue(all(status == "created" for status in first.values()), first)
        self.assertTrue(all(status == "unchanged" for status in install_local(self.main).values()))

    def test_unknown_cli_is_rejected(self):
        with self.assertRaises(InvalidInput):
            install_local(self.main, cli="vim")

    def test_claude_skill_and_agent_frontmatter(self):
        install_local(self.main, cli="claude")
        skill = frontmatter(self.read(".claude/skills/test-queue/SKILL.md"))
        self.assertLessEqual(len(skill["description"]), 300)
        self.assertEqual(skill["allowed-tools"], "Bash(python3 tools/tq.py *)")
        self.assertIn("when_to_use", skill)
        agent = frontmatter(self.read(".claude/agents/test-queue.md"))
        self.assertEqual((agent["model"], agent["tools"]), ("haiku", "Bash, Read"))
        self.assertIn("maxTurns", agent)
        self.assertNotIn("background", agent)
        self.assertIn("Monitor", self.read(".claude/skills/test-queue/SKILL.md"))
        self.assertIn("run_in_background", self.read(".claude/skills/test-queue/SKILL.md"))

    def test_shared_agents_skill_is_portable(self):
        install_local(self.main, cli="codex")
        text = self.read(".agents/skills/test-queue/SKILL.md")
        meta = frontmatter(text)
        self.assertEqual(set(meta), {"name", "description"})
        self.assertLessEqual(len(meta["description"]), 1000)
        self.assertTrue(all(word not in text for word in CLAUDE_ONLY_WORDS))
        self.assertIn("watch", text)
        self.assertIn("allow_implicit_invocation: true", self.read(".agents/skills/test-queue/agents/openai.yaml"))

    def test_codex_and_agy_subagents(self):
        install_local(self.main)
        document = tomllib.loads(self.read(".codex/agents/test-queue.toml"))
        self.assertTrue({"name", "description", "developer_instructions"} <= set(document))
        agy = self.read(".agents/agents/test-queue.md")
        self.assertEqual(frontmatter(agy)["tools"], "[read_file, run_command]")
        self.assertIn("commandExecutionPolicy", agy)
        self.assertNotIn("commandExecutionPolicy:", "\n".join(line for line in agy.splitlines()
                                                              if not line.startswith("#")))

    def test_every_template_waits_in_100_second_stretches(self):
        install_local(self.main)
        for name in (".claude/skills/test-queue/SKILL.md", ".claude/agents/test-queue.md",
                     ".agents/skills/test-queue/SKILL.md", ".codex/agents/test-queue.toml",
                     ".agents/agents/test-queue.md", "AGENTS.md"):
            self.assertIn("wait", self.read(name), name)
            self.assertIn("--timeout 100", self.read(name), name)
            self.assertNotIn("--timeout 300", self.read(name), name)

    def test_managed_block_is_short_and_gemini_gets_a_pointer(self):
        install_local(self.main)
        block = self.read("AGENTS.md")
        self.assertLessEqual(len(block.splitlines()), 40)
        self.assertEqual(block, self.read("CLAUDE.md"))
        pointer = self.read("GEMINI.md").split(BEGIN_MARKER)[1].split(END_MARKER)[0].strip().splitlines()
        self.assertEqual(len(pointer), 3)
        self.assertIn("AGENTS.md", "\n".join(pointer))

    def test_gemini_full_block_is_replaced_by_pointer(self):
        (self.main / "GEMINI.md").write_text("# g\n%s\nold full text\n%s\n" % (BEGIN_MARKER, END_MARKER))
        install_local(self.main, cli="agy")
        self.assertNotIn("old full text", self.read("GEMINI.md"))
        self.assertTrue(self.read("GEMINI.md").startswith("# g\n"))

    def test_claude_md_block_position_is_preserved_and_new_block_goes_on_top(self):
        (self.main / "CLAUDE.md").write_text("# a\n\n%s\nOLDBLOCKTEXT\n%s\n\n# tail\n" % (BEGIN_MARKER, END_MARKER))
        install_local(self.main, cli="claude")
        text = self.read("CLAUDE.md")
        self.assertTrue(text.startswith("# a\n"))
        self.assertTrue(text.endswith("# tail\n"))
        self.assertNotIn("OLDBLOCKTEXT", text)
        (self.main / "CLAUDE.md").write_text("# mine\nkeep\n")
        install_local(self.main, cli="claude")
        self.assertTrue(self.read("CLAUDE.md").startswith(BEGIN_MARKER))
        self.assertTrue(self.read("CLAUDE.md").endswith("# mine\nkeep\n"))

    def test_agents_md_block_is_appended(self):
        (self.main / "AGENTS.md").write_text("# mine\n")
        install_local(self.main, cli="codex")
        self.assertTrue(self.read("AGENTS.md").startswith("# mine\n"))


if __name__ == "__main__":
    unittest.main()
