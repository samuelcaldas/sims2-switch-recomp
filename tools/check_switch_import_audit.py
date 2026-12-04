"""Host tests for tools/audit_imports.py and docs/sot/switch-import-audit.md."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
SCRIPT = TOOLS / "audit_imports.py"
DOC = REPO / "docs" / "sot" / "switch-import-audit.md"


class AuditImportsTest(unittest.TestCase):
    def test_scan_host_exports_on_synthetic_dir(self):
        with tempfile.TemporaryDirectory() as tmp:
            host_dir = Path(tmp)
            (host_dir / "kernel32.c").write_text(
                'WINAPI_EXPORT(K32, GetTickCount, 0) { return 0; }\n'
                'WINAPI_EXPORT(K32, VirtualAlloc, 4) { return 0; }\n',
                encoding="utf-8",
            )
            proc = subprocess.run(
                [sys.executable, "-I", str(SCRIPT), "--scan-host-only", str(host_dir), "--json"],
                capture_output=True,
                text=True,
            )
            self.assertEqual(proc.returncode, 0, proc.stderr)
            data = json.loads(proc.stdout)
            self.assertIn("GetTickCount", data["implemented"])
            self.assertIn("VirtualAlloc", data["implemented"])


if __name__ == "__main__":
    unittest.main()
