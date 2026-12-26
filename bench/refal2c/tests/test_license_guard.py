import json
import os
import sys
import tempfile
import threading
import unittest
from datetime import datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import license_guard as G  # noqa: E402
import stamp_distribution as S  # noqa: E402


class GuardianCase(unittest.TestCase):
    def setUp(self):
        self._saved = dict(os.environ)
        for key in list(os.environ):
            if key.startswith(("REFAL2C_", "GUARDIAN_")):
                os.environ.pop(key, None)
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        os.environ["REFAL2C_GUARDIAN_STATE_DIR"] = str(self.root / "state")
        os.environ["REFAL2C_GUARDIAN_QUEUE_FILE"] = str(self.root / "queue.jsonl")

    def tearDown(self):
        os.environ.clear()
        os.environ.update(self._saved)
        self.tmp.cleanup()

    def test_identity_defaults_public(self):
        ident = G.build_identity()
        self.assertEqual(ident["product"], "refal2c-lineup")
        self.assertEqual(ident["build_id"], "unregistered")
        self.assertFalse(ident["telemetry_endpoint_configured"])
        self.assertFalse(G.notify("refal2c", "generate"))
        self.assertFalse(Path(os.environ["REFAL2C_GUARDIAN_QUEUE_FILE"]).exists())

    def test_manifest_detects_change(self):
        (self.root / "a.py").write_text("print('ok')\n", encoding="utf-8")
        manifest_file = S.write_manifest(self.root, {
            "build_id": "b1", "distribution_id": "d1", "recipient_id": "r1",
            "licensee_id": "", "license_required": False,
        })
        self.assertTrue(manifest_file.is_file())
        ok = G.verify_manifest(self.root)
        self.assertTrue(ok["ok"], ok)
        (self.root / "a.py").write_text("print('evil')\n", encoding="utf-8")
        bad = G.verify_manifest(self.root)
        self.assertFalse(bad["ok"])
        self.assertEqual(bad["changed"], ["a.py"])

    def test_entitlement_issue_verify_expire(self):
        exp = (datetime.now(timezone.utc) + timedelta(days=1)).isoformat()
        data = G.issue_entitlement(license_id="LIC-1", expires_at=exp, secret="s3cret")
        self.assertEqual(G.verify_entitlement(data, secret="s3cret")["license_id"], "LIC-1")
        with self.assertRaises(G.LicenseError):
            G.verify_entitlement(data, secret="wrong")
        old = G.issue_entitlement(
            license_id="LIC-0",
            expires_at=(datetime.now(timezone.utc) - timedelta(days=1)).isoformat(),
            secret="s3cret")
        with self.assertRaises(G.LicenseError):
            G.verify_entitlement(old, secret="s3cret")

    def test_notify_posts_minimal_payload(self):
        seen = {}

        class Handler(BaseHTTPRequestHandler):
            def do_POST(self):
                length = int(self.headers.get("Content-Length", "0"))
                seen["body"] = self.rfile.read(length).decode("utf-8")
                seen["auth"] = self.headers.get("Authorization", "")
                self.send_response(202)
                self.end_headers()

            def log_message(self, *args):
                pass

        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            url = f"http://127.0.0.1:{server.server_address[1]}/event"
            os.environ["REFAL2C_TELEMETRY_URL"] = url
            os.environ["REFAL2C_TELEMETRY_TOKEN"] = "tok123"
            self.assertTrue(G.notify("refal2c", "generate", target="go",
                                     input_mode="term", path="/secret/file"))
        finally:
            server.shutdown()
            server.server_close()
        payload = json.loads(seen["body"])
        self.assertEqual(payload["component"], "refal2c")
        self.assertEqual(payload["event"], "generate")
        self.assertEqual(payload["target"], "go")
        self.assertNotIn("path", payload)
        self.assertEqual(seen["auth"], "Bearer tok123")

    def test_notify_queues_when_endpoint_down(self):
        os.environ["REFAL2C_TELEMETRY_URL"] = "http://127.0.0.1:1/event"
        os.environ["REFAL2C_TELEMETRY_TIMEOUT"] = "0.2"
        self.assertFalse(G.notify("pcc_fn_judge", "start"))
        q = Path(os.environ["REFAL2C_GUARDIAN_QUEUE_FILE"])
        self.assertTrue(q.is_file())
        self.assertIn("pcc_fn_judge", q.read_text(encoding="utf-8"))

    def test_stamp_distribution(self):
        src = self.root / "src"
        src.mkdir()
        (src / "license_guard.py").write_text(
            'BUILD_ID = "__GUARDIAN_BUILD_ID__"\n', encoding="utf-8")
        (src / "tool.py").write_text("print('x')\n", encoding="utf-8")
        (src / "notes.log").write_text("mutable\n", encoding="utf-8")
        dst = self.root / "dst"
        summary = S.stamp_tree(
            src, dst,
            {"build_id": "build-1", "distribution_id": "dist-1",
             "recipient_id": "rcpt-1", "licensee_id": "lic-1",
             "license_required": False})
        self.assertEqual(summary["build_id"], "build-1")
        self.assertIn("build-1", (dst / "license_guard.py").read_text(encoding="utf-8"))
        self.assertTrue((dst / "BUILD_MANIFEST.json").is_file())
        self.assertFalse((dst / "notes.log").exists())
        self.assertTrue(S.verify_tree(dst)["ok"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
