"""Host tests for compose hardening (network_mode: none and user mapped via docker compose config --format json)."""
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import check_docker_config  # noqa: E402


class ComposeHardeningTest(unittest.TestCase):
    def test_rejects_service_without_network_none_or_user(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp) / "compose.yml"
            bad.write_text(
                "services:\n  bad_svc:\n    image: alpine:latest\n    environment:\n      - TZ=America/Sao_Paulo\n",
                encoding="utf-8",
            )
            errors = check_docker_config.validate_compose_hardening(bad, check_docker_config.DEFAULT_CONTEXT)
            self.assertTrue(errors, "expected hardening errors for bad_svc")


if __name__ == "__main__":
    unittest.main()

    def test_invalid_docker_context_reports_skipped(self):
        import os
        import subprocess
        env = dict(os.environ, SIMS2_DOCKER_CONTEXT="nonexistent-context-xyz")
        proc = subprocess.run(
            [sys.executable, str(TOOLS / "check_docker_config.py")],
            env=env, capture_output=True, text=True,
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertTrue(proc.stdout.startswith("SKIPPED:"), proc.stdout)
