import json
import re

from support import TempCase, unittest
import tq_print_config
from tq_context import make_context
from tq_errors import InvalidInput


class PrintConfigTest(TempCase):
    def setUp(self):
        super().setUp()
        self.context = make_context(self.main, self.main / "build" / "queue", {})

    def render(self, cli):
        return tq_print_config.render(self.context, cli)

    def test_claude_allow_rule_and_sandbox_note(self):
        text = self.render("claude")
        self.assertIn("Bash(python3 tools/tq.py:*)", text)
        self.assertIn("install-service", text)
        self.assertIn("https://code.claude.com/docs/en/permissions.md", text)
        self.assertRegex(text, r"UNVERIFIED[^\n]*(sandbox|writable)")

    def test_codex_writable_root_is_the_main_checkout_queue(self):
        text = self.render("codex")
        self.assertIn('[sandbox_workspace_write]\nwritable_roots = ["%s/build/queue"]' % self.main, text)
        self.assertIn("codex exec", text)
        self.assertIn("read-only", text)
        self.assertIn("~/.codex/config.toml", text)

    def test_agy_rules_mark_the_unverified_syntax(self):
        text = self.render("agy")
        self.assertIn("command(python3 tools/tq.py ...)", text)
        self.assertIn("write_file(%s/build/queue)" % self.main, text)
        self.assertIn("https://antigravity.google/docs/sandbox", text)
        self.assertRegex(text, r"UNVERIFIED[^\n]*write_file")

    def test_every_entry_has_why_doc_and_a_label(self):
        for cli in ("claude", "codex", "agy"):
            entries = [block for block in self.render(cli).split("\n\n") if "Setting:" in block]
            self.assertTrue(entries, cli)
            for block in entries:
                self.assertRegex(block, r"Setting: \[(OFFICIAL|UNVERIFIED)\]")
                self.assertIn("Why:", block)
                self.assertRegex(block, r"Doc: https://")

    def test_unknown_cli_and_no_files_written(self):
        with self.assertRaises(InvalidInput):
            self.render("vim")
        before = sorted(path.name for path in self.base.rglob("*"))
        self.render("codex")
        self.assertEqual(before, sorted(path.name for path in self.base.rglob("*")))


if __name__ == "__main__":
    unittest.main()
