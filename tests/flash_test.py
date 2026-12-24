"""Exercise installer safeguards without opening a serial port."""
from contextlib import redirect_stdout, redirect_stderr
import hashlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import flash


class InstallerTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.image = self.root / "symphony.bin"
        self.image.write_bytes(b"test")
        manifest = {"profile": "v11", "version": "test",
                    "sha256": {"symphony.bin": hashlib.sha256(b"test").hexdigest()}}
        (self.root / "manifest.json").write_text(json.dumps(manifest))
        self.chip = "Chip is ESP32-P4 (revision v1.3)\nDetected flash size: 16MB"
        self.security = "Secure Boot: Disabled\nFlash Encryption: Disabled"
        self.writes = []

    def run_tool(self, cmd, **kwargs):
        if "write_flash" in cmd:
            self.writes.append(cmd[cmd.index("write_flash") + 1:])
        output = self.chip if "flash_id" in cmd else self.security
        return subprocess.CompletedProcess(cmd, 0, output)

    def invoke(self, action="install", profile="v11"):
        argv = ["flash.py", action, "--port", "COM3", "--pcb", profile]
        with patch.object(flash, "HERE", self.root), patch.object(sys, "argv", argv), \
                patch.object(subprocess, "run", self.run_tool), \
                redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            flash.main()

    def test_layout(self):
        self.invoke()
        self.invoke("update")
        self.assertEqual(self.writes, [["@flash_args"], ["0x10000", "symphony.bin"]])

    def test_guardrails(self):
        with self.assertRaises(SystemExit):
            self.invoke(profile="v12")
        with self.assertRaises(SystemExit):
            self.invoke(profile="v20")
        original = self.chip
        for chip in (original.replace("v1.3", "v0.1"), original.replace("v1.3", "v3.2"), original.replace("16MB", "8MB"), ""):
            self.chip = chip
            with self.assertRaises(SystemExit):
                self.invoke()
        self.chip = original
        original = self.security
        for name in ("Secure Boot", "Flash Encryption"):
            self.security = original.replace(name + ": Disabled", name + ": Enabled")
            with self.assertRaises(SystemExit):
                self.invoke()
        self.security = original
        self.image.write_bytes(b"corrupt")
        with self.assertRaises(SystemExit):
            self.invoke("update")
        self.assertEqual(self.writes, [])


if __name__ == "__main__":
    unittest.main()
