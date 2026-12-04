from support import TempCase, unittest
from tq_install import install_local, BEGIN_MARKER, END_MARKER


class InstallTest(TempCase):
    def test_creates_files_and_is_idempotent(self):
        first = install_local(self.main)
        for name in (".claude/skills/test-queue/SKILL.md", ".claude/agents/test-queue.md",
                     "AGENTS.md", "GEMINI.md", "CLAUDE.md"):
            self.assertTrue((self.main / name).is_file(), name)
        self.assertIn("model: haiku", (self.main / ".claude/agents/test-queue.md").read_text())
        before = (self.main / "AGENTS.md").read_text()
        second = install_local(self.main)
        self.assertEqual(before, (self.main / "AGENTS.md").read_text())
        self.assertEqual(before.count(BEGIN_MARKER), 1)
        self.assertTrue(all(status == "unchanged" for status in second.values()), second)
        self.assertTrue(any(status == "created" for status in first.values()))

    def test_existing_agents_file_gets_section_appended_and_updated(self):
        (self.main / "AGENTS.md").write_text("# Mine\nkeep me\n")
        install_local(self.main)
        text = (self.main / "AGENTS.md").read_text()
        self.assertTrue(text.startswith("# Mine\nkeep me\n"))
        stale = text.replace("tq submit", "tq OLD") if "tq submit" in text else text + "x"
        start = text.index(BEGIN_MARKER)
        (self.main / "AGENTS.md").write_text(text[:start] + BEGIN_MARKER + "\nOLDBLOCKTEXT\n" + END_MARKER + "\ntail\n")
        install_local(self.main)
        updated = (self.main / "AGENTS.md").read_text()
        self.assertNotIn("OLDBLOCKTEXT", updated)
        self.assertTrue(updated.startswith("# Mine"))
        self.assertTrue(updated.rstrip().endswith(END_MARKER) or "tail" in updated)
        self.assertEqual(updated.count(BEGIN_MARKER), 1)

    def test_edited_file_needs_force(self):
        install_local(self.main)
        skill = self.main / ".claude/skills/test-queue/SKILL.md"
        skill.write_text("my edit")
        result = install_local(self.main)
        self.assertEqual(skill.read_text(), "my edit")
        self.assertEqual(result[".claude/skills/test-queue/SKILL.md"], "kept-edited")
        install_local(self.main, force=True)
        self.assertNotEqual(skill.read_text(), "my edit")


if __name__ == "__main__":
    unittest.main()
