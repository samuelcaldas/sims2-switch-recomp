#!/usr/bin/env python3
"""Host unit tests for tools/run_android_verify.py using a fake docker binary."""
from __future__ import annotations

import json
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SCRIPT = TOOLS / "run_android_verify.py"


FAKE_DOCKER_TEMPLATE = """#!/usr/bin/env python3
import sys
args = sys.argv[1:]
check = args[-1]
if "{fail_check}" and "{fail_check}" in check:
    print("simulated failure", file=sys.stderr)
    sys.exit(1)
print(f"OK {{check}}")
"""


class RunAndroidVerifyTest(unittest.TestCase):
    def _make_fake_docker(self, tmp_path: Path, fail_check: str = "") -> Path:
        fake = tmp_path / "docker"
        fake.write_text(FAKE_DOCKER_TEMPLATE.format(fail_check=fail_check), encoding="utf-8")
        fake.chmod(fake.stat().st_mode | stat.S_IEXEC)
        return fake

    def test_all_linux_checks_pass_and_windows_skipped(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            fake = self._make_fake_docker(Path(tmp))
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--docker-bin", str(fake)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            data = json.loads(proc.stdout)
            statuses = {r["check"]: r["status"] for r in data["results"]}
            self.assertEqual(statuses["tools/check_zig_build.py"], "PASS")
            self.assertEqual(statuses["tools/check_guest_mem_routing.py"], "PASS")
            self.assertEqual(statuses["tools/check_platform_guards.py"], "PASS")
            self.assertEqual(statuses["tools/check_memory_metadata.py"], "SKIPPED")

    def test_failed_check_returns_nonzero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            fake = self._make_fake_docker(Path(tmp), fail_check="check_platform_guards.py")
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--docker-bin", str(fake)],
                capture_output=True, text=True,
            )
            self.assertEqual(proc.returncode, 1)
            data = json.loads(proc.stdout)
            statuses = {r["check"]: r["status"] for r in data["results"]}
            self.assertEqual(statuses["tools/check_platform_guards.py"], "FAIL")

    def test_failure_reason_comes_from_stderr_not_a_success_line_on_stdout(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            fake = Path(tmp) / "docker"
            fake.write_text(
                "#!/usr/bin/env python3\n"
                "import sys\n"
                "print('stage one passed')\n"
                "print('dlmalloc missing: init the submodule', file=sys.stderr)\n"
                "sys.exit(1)\n",
                encoding="utf-8",
            )
            fake.chmod(fake.stat().st_mode | stat.S_IEXEC)
            proc = subprocess.run(
                [sys.executable, str(SCRIPT), "--docker-bin", str(fake)],
                capture_output=True, text=True,
            )
            data = json.loads(proc.stdout)
            reasons = {r["check"]: r["reason"] for r in data["results"]}
            self.assertIn("dlmalloc missing", reasons["tools/check_guest_mem_routing.py"])


if __name__ == "__main__":
    unittest.main()
