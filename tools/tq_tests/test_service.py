from unittest import mock

from support import TempCase, unittest
import tq_service
from tq_context import make_context

COMMANDS = "systemctl --user daemon-reload && systemctl --user enable --now sims2-tq"


class ServiceTest(TempCase):
    def setUp(self):
        super().setUp()
        self.context = make_context(self.main, self.root, {})
        self.home = self.base / "home"
        self.unit = self.home / ".config" / "systemd" / "user" / "sims2-tq.service"

    def report(self, **options):
        with mock.patch("subprocess.run") as run, mock.patch("subprocess.Popen") as popen:
            document = tq_service.install_service(self.context, self.home, **options)
        self.assertFalse(run.called or popen.called, "systemctl or any process must never be started")
        return document

    def test_unit_text_runs_main_checkout_daemon_with_restart_and_env(self):
        text = tq_service.render_unit(self.context)
        self.assertIn("ExecStart=/usr/bin/env python3 %s/tools/tq.py daemon" % self.main, text)
        self.assertIn("WorkingDirectory=%s" % self.main, text)
        self.assertIn("Restart=on-failure", text)
        self.assertIn("Environment=TQ_ROOT=%s" % self.root, text)
        self.assertIn("Environment=TQ_MAIN_CHECKOUT=%s" % self.main, text)
        self.assertIn("WantedBy=default.target", text)

    def test_default_prints_only_and_names_the_owner_commands(self):
        document = self.report()
        self.assertFalse(self.unit.exists())
        self.assertEqual(document["status"], "not-written")
        self.assertEqual(document["commands"], COMMANDS)
        self.assertIn("[Service]", document["unit"])

    def test_write_creates_is_idempotent_and_protects_edits(self):
        self.assertEqual(self.report(write=True)["status"], "created")
        self.assertEqual(self.report(write=True)["status"], "unchanged")
        self.unit.write_text("# my edit\n")
        self.assertEqual(self.report(write=True)["status"], "kept-edited")
        self.assertEqual(self.unit.read_text(), "# my edit\n")
        self.assertEqual(self.report(write=True, force=True)["status"], "updated")

    def test_paths_with_spaces_are_quoted(self):
        spaced = make_context(self.base / "my repo", self.root, {})
        self.assertIn('ExecStart=/usr/bin/env python3 "%s/tools/tq.py" daemon' % spaced.main,
                      tq_service.render_unit(spaced))

    def test_rendered_text_is_a_valid_unit_when_commands_are_comments(self):
        text = tq_service.printable(self.report())
        self.assertTrue(text.rstrip().splitlines()[-1].startswith("# systemctl"))


if __name__ == "__main__":
    unittest.main()
