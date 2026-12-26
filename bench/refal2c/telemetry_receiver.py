#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Minimal guardian telemetry receiver (stdlib only).

Run it on a host you control, behind HTTPS (for example a reverse proxy),
and point stamped builds at ``POST /event``.  Every accepted event is:

* appended as one JSON line to the log file;
* printed to stderr as a one-line ``GUARDIAN-EVENT ...`` alert;
* optionally forwarded to a webhook URL taken from the environment
  (``GUARDIAN_WEBHOOK_URL``) — useful for chat/email bridges you operate.

The receiver stores only the allow-listed identity/event fields below.
It never receives source code, file names or program inputs from
``license_guard`` events.

The shared token is a routing label, not a strong secret: anyone who has a
stamped copy can read it.  Use the receiver for notification and accounting,
and put real access control (mTLS, IP allow-list, reverse-proxy auth) in
front of it when needed.
"""
from __future__ import annotations

import argparse
import hmac
import json
import os
import sys
import threading
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from datetime import datetime, timezone
from pathlib import Path

ALLOWED_FIELDS = {
    "ts", "event", "component", "product", "version", "python",
    "build_id", "distribution_id", "recipient_id", "licensee_id",
    "license_required", "target", "input_mode", "style", "result",
    "event_code", "judge", "harness", "clause",
}
MAX_BODY = 64 * 1024


def sanitize(payload: dict) -> dict:
    out = {}
    for key in sorted(ALLOWED_FIELDS & payload.keys()):
        value = payload[key]
        if isinstance(value, (str, int, float, bool)) or value is None:
            out[key] = value
    return out


class ReceiverState:
    def __init__(self, log_path: Path, token: str = "", webhook_url: str = ""):
        self.log_path = Path(log_path)
        self.token = token or ""
        self.webhook_url = webhook_url or ""
        self.lock = threading.Lock()
        self.log_path.parent.mkdir(parents=True, exist_ok=True)

    def token_ok(self, headers) -> bool:
        if not self.token:
            return True
        auth = headers.get("Authorization", "")
        presented = auth[7:] if auth.lower().startswith("bearer ") else headers.get("X-Guardian-Token", "")
        return hmac.compare_digest(str(presented), self.token)

    def record(self, payload: dict) -> dict:
        event = sanitize(payload)
        event["received_at"] = datetime.now(timezone.utc).isoformat()
        line = json.dumps(event, sort_keys=True, ensure_ascii=False)
        with self.lock:
            with open(self.log_path, "a", encoding="utf-8") as fh:
                fh.write(line + "\n")
        print(
            "GUARDIAN-EVENT "
            f"component={event.get('component', '?')} "
            f"event={event.get('event', '?')} "
            f"build={event.get('build_id', '?')} "
            f"distribution={event.get('distribution_id', '?')} "
            f"recipient={event.get('recipient_id', '?')} "
            f"result={event.get('result', '-')}",
            file=sys.stderr, flush=True,
        )
        if self.webhook_url:
            try:
                req = urllib.request.Request(
                    self.webhook_url, data=line.encode("utf-8"), method="POST")
                req.add_header("Content-Type", "application/json")
                urllib.request.urlopen(req, timeout=3).close()
            except Exception as exc:  # notification must not lose the event
                print(f"GUARDIAN-WEBHOOK-FAILED {exc}", file=sys.stderr, flush=True)
        return event


def make_handler(state: ReceiverState):
    class Handler(BaseHTTPRequestHandler):
        server_version = "GuardianReceiver/1.0"

        def log_message(self, fmt, *args):  # keep stderr for alerts only
            return

        def _json(self, code, obj):
            body = json.dumps(obj, sort_keys=True).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/health":
                self._json(200, {"ok": True})
            else:
                self._json(404, {"ok": False, "error": "not found"})

        def do_POST(self):
            if self.path != "/event":
                self._json(404, {"ok": False, "error": "not found"})
                return
            if not state.token_ok(self.headers):
                self._json(401, {"ok": False, "error": "unauthorized"})
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                length = -1
            if length < 0 or length > MAX_BODY:
                self._json(413, {"ok": False, "error": "body too large"})
                return
            raw = self.rfile.read(length) if length else b""
            try:
                payload = json.loads(raw.decode("utf-8"))
                if not isinstance(payload, dict):
                    raise ValueError("JSON object expected")
            except Exception as exc:
                self._json(400, {"ok": False, "error": str(exc)})
                return
            state.record(payload)
            self._json(202, {"ok": True})

    return Handler


def serve(host="127.0.0.1", port=8765, log="guardian-events.jsonl",
          token="", webhook_url="") -> ThreadingHTTPServer:
    state = ReceiverState(Path(log), token=token, webhook_url=webhook_url)
    server = ThreadingHTTPServer((host, int(port)), make_handler(state))
    if host not in {"127.0.0.1", "::1", "localhost"}:
        print("GUARDIAN-WARN binding a non-local address: put HTTPS and "
              "access control in front of this receiver", file=sys.stderr, flush=True)
    return server


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(prog="telemetry_receiver")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--log", default="guardian-events.jsonl")
    parser.add_argument("--token-env", default="GUARDIAN_TELEMETRY_TOKEN")
    parser.add_argument("--webhook-url-env", default="GUARDIAN_WEBHOOK_URL")
    args = parser.parse_args(argv)
    token = os.environ.get(args.token_env, "")
    webhook = os.environ.get(args.webhook_url_env, "")
    server = serve(args.host, args.port, args.log, token, webhook)
    host, port = server.server_address[:2]
    print(f"GUARDIAN-RECEIVER http://{host}:{port}/event log={args.log} "
          f"token={'set' if token else 'not set'} webhook={'set' if webhook else 'not set'}",
          file=sys.stderr, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
