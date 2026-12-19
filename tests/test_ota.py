"""Exercise the release tools locally with disposable keys and dummy bytes only."""
import json
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ReleaseTest(unittest.TestCase):
    def test_publish(self):
        with TemporaryDirectory() as folder:
            d = Path(folder)
            env = dict(os.environ, OTA_KEY_DIR=str(d / "keys"))
            build, packages, live = d / "app.bin", d / "out", d / "live"
            build.write_bytes(b"\xe9test image")

            def tool(*args, ok=True):
                proc = subprocess.run([sys.executable, ROOT / "tools/ota_tool.py", *args], env=env, capture_output=True)
                self.assertEqual(proc.returncode == 0, ok, proc.stderr)

            def publish(raw, image, ok=True):
                proc = subprocess.run([sys.executable, ROOT / "server/receive.py", live, str(len(raw))],
                                      input=raw + image, capture_output=True)
                self.assertEqual(proc.returncode == 0, ok, proc.stderr)

            tool("header", "--version", "1", "--out", d / "test.h")
            for bad in ("0", "-1", "4294967296"):
                tool("pack", "--bin", build, "--version", bad, "--out-dir", packages, ok=False)
            for version in range(1, 5):
                tool("pack", "--bin", build, "--version", str(version), "--out-dir", packages)
                tool("verify", "--dir", packages, "--bin", build)
                raw = (packages / "manifest.bin").read_bytes()
                image = (packages / f"fw-{version}.enc").read_bytes()
                publish(raw, image)
                if version == 1:
                    first = (raw, image)
            publish(raw, image)  # identical retry
            publish(*first, ok=False)
            publish(raw, image[:-1], ok=False)
            publish(raw, image + b"x", ok=False)
            changed = bytes([image[0] ^ 1]) + image[1:]
            publish(raw, changed, ok=False)
            # A higher version makes each failure exercise the metadata check, not the downgrade guard.
            meta = dict(json.loads(raw[64:]), version=5, file="fw-5.enc")
            for change in ({"layout": "other"}, {"file": "fw-6.enc"}, {"project": "other"}, {"board": "other"}, {"size": 0}):
                publish(raw[:64] + json.dumps({**meta, **change}).encode(), image, ok=False)
            self.assertEqual((live / "manifest.bin").read_bytes(), raw)
            self.assertEqual((live / "fw-4.enc").read_bytes(), image)
            self.assertEqual(sorted(p.name for p in live.glob("*.enc")), ["fw-2.enc", "fw-3.enc", "fw-4.enc"])
            (live / "manifest.bin").write_bytes(bytes([raw[0] ^ 1]) + raw[1:])
            tool("verify", "--dir", live, ok=False)
            (live / "manifest.bin").write_bytes(raw)
            (live / "fw-4.enc").write_bytes(changed)
            tool("verify", "--dir", live, ok=False)
            (d / "keys/update.key").unlink()
            tool("header", "--version", "5", "--out", d / "test.h", ok=False)
            self.assertFalse((d / "keys/update.key").exists())


if __name__ == "__main__":
    unittest.main()
