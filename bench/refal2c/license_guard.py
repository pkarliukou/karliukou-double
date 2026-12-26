#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Transparent distribution guardian for the refal2c / PCC judge lineup.

What this module does
---------------------
* carries a build / distribution / recipient identity (stamped at
  distribution time by ``stamp_distribution.py``);
* verifies ``BUILD_MANIFEST.json`` (SHA-256 of every shipped file) so a
  modified copy is detectable;
* optionally checks a signed entitlement (licence) file for private or
  commercial builds;
* optionally sends a *minimal* telemetry event (identity + event name only,
  no file names, paths, sources or user data) to an HTTPS endpoint that the
  distributor configured in advance.  Telemetry is OFF unless an endpoint is
  configured, and can always be disabled with ``REFAL2C_NO_TELEMETRY=1``.

What it deliberately does NOT do
--------------------------------
* no hidden behaviour: every feature is documented here and in
  GUARDIAN_README.md;
* no data destruction, covert sabotage or remote code execution;
* no telemetry in the default public build (no endpoint configured);
* it cannot stop a determined user who controls the machine and edits the
  source — it provides provenance, accountability and a licence gate for
  cooperating deployments, not magic copy protection.

Environment variables
---------------------
REFAL2C_BUILD_ID / REFAL2C_DISTRIBUTION_ID / REFAL2C_RECIPIENT_ID
    Identity overrides, used only while the stamped constants still contain
    their ``__GUARDIAN_...__`` placeholders.
REFAL2C_LICENSE_FILE, REFAL2C_LICENSE_REQUIRED, REFAL2C_LICENSE_HMAC_SECRET
    Entitlement checking (see ``check_license``).
REFAL2C_TELEMETRY_URL, REFAL2C_TELEMETRY_TOKEN, REFAL2C_NO_TELEMETRY
    Minimal event notification.  The token is only a shared label checked by
    the receiver; anyone holding this file can read it, so it is not a
    security boundary.
REFAL2C_GUARDIAN_QUEUE, REFAL2C_GUARDIAN_QUEUE_FILE, REFAL2C_GUARDIAN_STATE_FILE
    Offline queue / once-per-day bookkeeping for notification events.
"""
from __future__ import annotations

import argparse
import hashlib
import hmac
import json
import os
import platform
import re
import sys
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

# --------------------------------------------------------------------------
# Stamped identity.  stamp_distribution.py replaces the __GUARDIAN_...__
# placeholders in distributed copies.  Do not edit a stamped copy by hand:
# BUILD_MANIFEST.json will (intentionally) stop matching.
# --------------------------------------------------------------------------
PRODUCT_NAME = "refal2c-lineup"
PRODUCT_VERSION = "2026.12.guardian1"
BUILD_ID = "__GUARDIAN_BUILD_ID__"
DISTRIBUTION_ID = "__GUARDIAN_DISTRIBUTION_ID__"
RECIPIENT_ID = "__GUARDIAN_RECIPIENT_ID__"
LICENSEE_ID = "__GUARDIAN_LICENSEE_ID__"
TELEMETRY_ENDPOINT = "__GUARDIAN_TELEMETRY_ENDPOINT__"
TELEMETRY_TOKEN = "__GUARDIAN_TELEMETRY_TOKEN__"
LICENSE_REQUIRED_TEXT = "__GUARDIAN_LICENSE_REQUIRED__"

MANIFEST_NAME = "BUILD_MANIFEST.json"
MANIFEST_SCHEMA = "refal2c-guardian-manifest/v1"

_TRUTHY = {"1", "true", "yes", "on"}
_SAFE_ID_RE = re.compile(r"[^A-Za-z0-9_@.:+\-]+")


class LicenseError(RuntimeError):
    """Raised when a required entitlement is missing, expired or invalid."""


def _is_placeholder(value) -> bool:
    return isinstance(value, str) and value.startswith("__GUARDIAN_") and value.endswith("__")


def _truthy(value) -> bool:
    return str(value).strip().lower() in _TRUTHY


def _clean_id(value, fallback="unregistered", limit=128) -> str:
    text = _SAFE_ID_RE.sub("_", str(value or "")).strip("._-")
    return (text or fallback)[:limit]


def _identity_value(constant, env_name, fallback="unregistered") -> str:
    if constant == "":
        return ""
    if not _is_placeholder(constant):
        return _clean_id(constant, fallback)
    return _clean_id(os.environ.get(env_name, ""), fallback)


def license_required() -> bool:
    if not _is_placeholder(LICENSE_REQUIRED_TEXT):
        return _truthy(LICENSE_REQUIRED_TEXT)
    return _truthy(os.environ.get("REFAL2C_LICENSE_REQUIRED", ""))


def build_identity() -> dict:
    """Return the non-secret identity stamped into this copy."""
    return {
        "product": PRODUCT_NAME,
        "version": PRODUCT_VERSION,
        "build_id": _identity_value(BUILD_ID, "REFAL2C_BUILD_ID"),
        "distribution_id": _identity_value(DISTRIBUTION_ID, "REFAL2C_DISTRIBUTION_ID"),
        "recipient_id": _identity_value(RECIPIENT_ID, "REFAL2C_RECIPIENT_ID"),
        "licensee_id": _identity_value(LICENSEE_ID, "REFAL2C_LICENSEE_ID"),
        "license_required": license_required(),
        "telemetry_endpoint_configured": bool(_telemetry_endpoint()),
    }


# --------------------------------------------------------------------------
# Manifest (tamper evidence / provenance)
# --------------------------------------------------------------------------

def sha256_file(path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _manifest_base(base=None) -> Path:
    if base is not None:
        return Path(base).resolve()
    return Path(__file__).resolve().parent


def load_manifest(base=None):
    path = _manifest_base(base) / MANIFEST_NAME
    if not path.is_file():
        return None
    with open(path, encoding="utf-8") as fh:
        data = json.load(fh)
    if not isinstance(data, dict) or not isinstance(data.get("files"), dict):
        raise LicenseError(f"malformed manifest: {path}")
    return data


_EXCLUDED_PARTS = {"__pycache__", ".git"}
_EXCLUDED_NAMES = {MANIFEST_NAME, "log.jsonl"}


def _iter_manifest_files(base: Path):
    for path in sorted(base.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(base)
        if any(part in _EXCLUDED_PARTS for part in rel.parts):
            continue
        if rel.name in _EXCLUDED_NAMES or rel.suffix in {".pyc", ".log"}:
            continue
        yield rel.as_posix(), path


def verify_manifest(base=None, manifest=None) -> dict:
    """Recompute SHA-256 hashes and compare them with the manifest.

    Missing or changed files make the result not-ok.  Extra files are only
    reported (build artefacts legitimately appear next to a stamped source
    tree) and do not by themselves fail verification.
    """
    root = _manifest_base(base)
    if manifest is None:
        manifest = load_manifest(root)
    if manifest is None:
        return {"status": "absent", "ok": True, "checked": 0,
                "missing": [], "changed": [], "extra": []}

    expected = manifest.get("files", {})
    actual = {}
    for rel, path in _iter_manifest_files(root):
        actual[rel] = sha256_file(path)

    missing = sorted(set(expected) - set(actual))
    changed = sorted(rel for rel in expected.keys() & actual.keys()
                     if expected[rel] != actual[rel])
    extra = sorted(set(actual) - set(expected))
    return {
        "status": "ok" if not missing and not changed else "mismatch",
        "ok": not missing and not changed,
        "checked": len(actual),
        "missing": missing,
        "changed": changed,
        "extra": extra,
        "build_id": manifest.get("build_id"),
        "distribution_id": manifest.get("distribution_id"),
        "recipient_id": manifest.get("recipient_id"),
    }


# --------------------------------------------------------------------------
# Entitlement (licence file) checking
# --------------------------------------------------------------------------

def _parse_time(value) -> datetime:
    if isinstance(value, (int, float)):
        return datetime.fromtimestamp(float(value), tz=timezone.utc)
    text = str(value).strip()
    if text.endswith("Z"):
        text = text[:-1] + "+00:00"
    dt = datetime.fromisoformat(text)
    if dt.tzinfo is None:
        dt = dt.replace(tzinfo=timezone.utc)
    return dt.astimezone(timezone.utc)


def _canonical(payload: dict) -> bytes:
    body = {k: v for k, v in payload.items() if k != "signature"}
    return json.dumps(body, sort_keys=True, separators=(",", ":"),
                      ensure_ascii=False).encode("utf-8")


def issue_entitlement(*, license_id, expires_at, secret, licensee_id="",
                      distribution_id="", build_id="", features=None,
                      issuer=PRODUCT_NAME) -> dict:
    """Create an HMAC-signed entitlement.  Keep ``secret`` on the issuer side."""
    payload = {
        "license_id": str(license_id),
        "licensee_id": str(licensee_id or ""),
        "distribution_id": str(distribution_id or ""),
        "build_id": str(build_id or ""),
        "expires_at": str(expires_at),
        "features": list(features or []),
        "issuer": str(issuer),
    }
    payload["signature"] = hmac.new(
        str(secret).encode("utf-8"), _canonical(payload), hashlib.sha256
    ).hexdigest()
    return payload


def verify_entitlement(data, secret=None, now=None) -> dict:
    if not isinstance(data, dict):
        raise LicenseError("entitlement must be a JSON object")
    if not str(data.get("license_id", "")).strip():
        raise LicenseError("entitlement has no license_id")

    secret = secret if secret is not None else os.environ.get(
        "REFAL2C_LICENSE_HMAC_SECRET", "")
    if secret:
        expected = hmac.new(str(secret).encode("utf-8"), _canonical(data),
                            hashlib.sha256).hexdigest()
        if not hmac.compare_digest(expected, str(data.get("signature", ""))):
            raise LicenseError("entitlement signature mismatch")
    elif "signature" in data:
        # A signed entitlement without its verification secret must fail
        # closed in a managed deployment; public builds never reach here.
        raise LicenseError("entitlement verification secret is not configured")

    try:
        expires = _parse_time(data.get("expires_at", ""))
    except Exception as exc:
        raise LicenseError(f"entitlement expires_at is invalid: {exc}") from exc
    moment = now or datetime.now(timezone.utc)
    if moment.tzinfo is None:
        moment = moment.replace(tzinfo=timezone.utc)
    if expires <= moment.astimezone(timezone.utc):
        raise LicenseError("entitlement has expired")

    ident = build_identity()
    for field in ("distribution_id", "build_id"):
        wanted = str(data.get(field, "") or "")
        current = ident[field]
        if wanted and current != "unregistered" and wanted != current:
            raise LicenseError(
                f"entitlement {field} mismatch: entitlement={wanted} build={current}")
    return data


def check_license(path=None, require=None, secret=None) -> dict:
    """Check the entitlement if this build requires one.

    Returns a small status dict.  Raises :class:`LicenseError` with a clear,
    user-facing message when a required entitlement is missing or invalid.
    """
    required = license_required() if require is None else bool(require)
    lic_path = path or os.environ.get("REFAL2C_LICENSE_FILE", "")
    if not required and not lic_path:
        return {"mode": "public", "ok": True, "license_id": ""}
    if not lic_path:
        raise LicenseError(
            "a licence file is required for this build; set "
            "REFAL2C_LICENSE_FILE or obtain an entitlement from the licensor")
    lic_file = Path(lic_path).expanduser()
    if not lic_file.is_file():
        raise LicenseError(f"licence file not found: {lic_file}")
    try:
        data = json.loads(lic_file.read_text(encoding="utf-8"))
    except Exception as exc:
        raise LicenseError(f"cannot read licence file {lic_file}: {exc}") from exc
    data = verify_entitlement(data, secret=secret)
    return {"mode": "licensed", "ok": True,
            "license_id": data.get("license_id", ""),
            "expires_at": data.get("expires_at", "")}


# --------------------------------------------------------------------------
# Minimal telemetry (explicitly configured endpoint only)
# --------------------------------------------------------------------------

def _telemetry_disabled() -> bool:
    return _truthy(os.environ.get("REFAL2C_NO_TELEMETRY", ""))


def _telemetry_endpoint(explicit=None):
    if explicit:
        return str(explicit)
    env = os.environ.get("REFAL2C_TELEMETRY_URL", "")
    if env:
        return env
    if not _is_placeholder(TELEMETRY_ENDPOINT) and TELEMETRY_ENDPOINT:
        return TELEMETRY_ENDPOINT
    return ""


def _telemetry_token(explicit=None):
    if explicit:
        return str(explicit)
    env = os.environ.get("REFAL2C_TELEMETRY_TOKEN", "")
    if env:
        return env
    if not _is_placeholder(TELEMETRY_TOKEN) and TELEMETRY_TOKEN:
        return TELEMETRY_TOKEN
    return ""


def _cache_dir() -> Path:
    override = os.environ.get("REFAL2C_GUARDIAN_STATE_DIR", "")
    if override:
        return Path(override).expanduser()
    xdg = os.environ.get("XDG_CACHE_HOME", "")
    root = Path(xdg).expanduser() if xdg else Path.home() / ".cache"
    return root / "refal2c"


def queue_path() -> Path:
    override = os.environ.get("REFAL2C_GUARDIAN_QUEUE_FILE", "")
    if override:
        return Path(override).expanduser()
    return _cache_dir() / "guardian-events.jsonl"


def state_path() -> Path:
    override = os.environ.get("REFAL2C_GUARDIAN_STATE_FILE", "")
    if override:
        return Path(override).expanduser()
    return _cache_dir() / "guardian-state.json"


_ALLOWED_EXTRA = {
    "target", "input_mode", "style", "result", "event_code", "judge",
    "harness", "clause",
}


def event_payload(component, event, **extra) -> dict:
    payload = {
        "ts": datetime.now(timezone.utc).isoformat(),
        "event": _clean_id(event, "event", 64),
        "component": _clean_id(component, "component", 64),
        "product": PRODUCT_NAME,
        "version": PRODUCT_VERSION,
        "python": platform.python_version(),
    }
    payload.update(build_identity())
    payload.pop("telemetry_endpoint_configured", None)
    for key, value in extra.items():
        if key in _ALLOWED_EXTRA and isinstance(value, (str, int, float, bool)):
            payload[key] = _clean_id(value, "", 128) if isinstance(value, str) else value
    return payload


def queue_event(payload) -> Path:
    path = queue_path()
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "a", encoding="utf-8") as fh:
        fh.write(json.dumps(payload, sort_keys=True, ensure_ascii=False) + "\n")
    return path


def send_payload(payload, endpoint=None, token=None, timeout=None) -> bool:
    url = _telemetry_endpoint(endpoint)
    if not url or _telemetry_disabled():
        return False
    if not (url.startswith("https://") or url.startswith("http://")):
        raise ValueError("telemetry endpoint must be http(s)://")
    if timeout is None:
        try:
            timeout = float(os.environ.get("REFAL2C_TELEMETRY_TIMEOUT", "2.0"))
        except ValueError:
            timeout = 2.0
    body = json.dumps(payload, sort_keys=True, ensure_ascii=False).encode("utf-8")
    req = urllib.request.Request(url, data=body, method="POST")
    req.add_header("Content-Type", "application/json")
    req.add_header("User-Agent", f"{PRODUCT_NAME}/{PRODUCT_VERSION}")
    tok = _telemetry_token(token)
    if tok:
        req.add_header("Authorization", f"Bearer {tok}")
    with urllib.request.urlopen(req, timeout=timeout) as response:
        return 200 <= int(response.status) < 300


def flush_queue(endpoint=None, token=None, timeout=None, limit=50) -> int:
    """Send queued events; failed events stay queued.  Returns sent count."""
    path = queue_path()
    if not path.is_file() or _telemetry_disabled() or not _telemetry_endpoint(endpoint):
        return 0
    lines = [ln for ln in path.read_text(encoding="utf-8").splitlines() if ln.strip()]
    sent = 0
    remaining = []
    for line in lines:
        if sent >= limit:
            remaining.append(line)
            continue
        try:
            payload = json.loads(line)
            if send_payload(payload, endpoint=endpoint, token=token, timeout=timeout):
                sent += 1
            else:
                remaining.append(line)
        except Exception:
            remaining.append(line)
    tmp = path.with_suffix(path.suffix + ".tmp")
    with open(tmp, "w", encoding="utf-8") as fh:
        for line in remaining:
            fh.write(line + "\n")
    os.replace(tmp, path)
    return sent


def notify(component, event, **extra) -> bool:
    """Send one minimal event if an endpoint is configured.

    Returns True when delivered.  With no endpoint this is a no-op (unless
    ``REFAL2C_GUARDIAN_QUEUE=1`` asks for local queueing).  Failures are
    queued for a later attempt instead of disturbing the main program.
    """
    if _telemetry_disabled():
        return False
    payload = event_payload(component, event, **extra)
    if not _telemetry_endpoint():
        if _truthy(os.environ.get("REFAL2C_GUARDIAN_QUEUE", "")):
            queue_event(payload)
        return False
    try:
        flush_queue(limit=20)
    except Exception:
        pass
    try:
        return send_payload(payload)
    except Exception:
        try:
            queue_event(payload)
        except Exception:
            pass
        return False


def _notify_start_once(component) -> bool:
    if _telemetry_disabled() or not _telemetry_endpoint():
        return False
    ident = build_identity()
    day = datetime.now(timezone.utc).date().isoformat()
    key_src = "|".join([
        ident["build_id"], ident["distribution_id"], ident["recipient_id"],
        _clean_id(component, "component", 64), day,
    ])
    key = hashlib.sha256(key_src.encode("utf-8")).hexdigest()
    path = state_path()
    state = {}
    try:
        if path.is_file():
            state = json.loads(path.read_text(encoding="utf-8"))
            if not isinstance(state, dict):
                state = {}
    except Exception:
        state = {}
    # Prune old bookkeeping.
    state = {k: v for k, v in state.items() if isinstance(v, str) and v >= day}
    if key in state:
        return False
    state[key] = day
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(path.suffix + ".tmp")
        tmp.write_text(json.dumps(state, sort_keys=True), encoding="utf-8")
        os.replace(tmp, path)
    except Exception:
        pass
    return notify(component, "start")


def guard_start(component, require=None) -> dict:
    """Entry hook for programs in the lineup.

    Verifies the distribution manifest when one is present, checks the
    entitlement when this build requires it, and sends at most one start
    event per component per UTC day when a telemetry endpoint was explicitly
    configured by the distributor.  In a plain public checkout (no manifest,
    no licence requirement, no endpoint) it is a no-op.
    """
    result = verify_manifest()
    if not result["ok"] and not _truthy(
            os.environ.get("REFAL2C_GUARDIAN_ALLOW_MANIFEST_MISMATCH", "")):
        raise LicenseError(
            "distribution manifest mismatch "
            f"(missing={result['missing'][:5]} changed={result['changed'][:5]}); "
            "this copy does not match its signed-off build manifest.  "
            "Set REFAL2C_GUARDIAN_ALLOW_MANIFEST_MISMATCH=1 only for local development.")
    status = check_license(require=require)
    notified = False
    try:
        notified = _notify_start_once(component)
    except Exception:
        notified = False
    return {"identity": build_identity(), "manifest": result,
            "license": status, "notified": notified}


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------

def _main(argv=None) -> int:
    parser = argparse.ArgumentParser(prog="license_guard")
    sub = parser.add_subparsers(dest="cmd", required=True)

    sub.add_parser("identity")
    p_verify = sub.add_parser("verify-manifest")
    p_verify.add_argument("--base", default="")

    p_check = sub.add_parser("check-license")
    p_check.add_argument("--file", default="")
    p_check.add_argument("--require", action="store_true")

    p_issue = sub.add_parser("issue-license")
    p_issue.add_argument("--license-id", required=True)
    p_issue.add_argument("--expires-at", required=True)
    p_issue.add_argument("--secret-env", default="REFAL2C_LICENSE_HMAC_SECRET")
    p_issue.add_argument("--licensee-id", default="")
    p_issue.add_argument("--distribution-id", default="")
    p_issue.add_argument("--build-id", default="")
    p_issue.add_argument("--feature", action="append", default=[])
    p_issue.add_argument("--output", default="")

    p_send = sub.add_parser("send-test")
    p_send.add_argument("--component", default="license_guard")
    p_send.add_argument("--endpoint", default="")
    p_send.add_argument("--token-env", default="REFAL2C_TELEMETRY_TOKEN")

    sub.add_parser("flush-queue")

    args = parser.parse_args(argv)
    try:
        if args.cmd == "identity":
            print(json.dumps(build_identity(), indent=2, sort_keys=True))
        elif args.cmd == "verify-manifest":
            result = verify_manifest(args.base or None)
            print(json.dumps(result, indent=2, sort_keys=True))
            return 0 if result["ok"] else 4
        elif args.cmd == "check-license":
            print(json.dumps(
                check_license(args.file or None, require=args.require or None),
                indent=2, sort_keys=True))
        elif args.cmd == "issue-license":
            secret = os.environ.get(args.secret_env, "")
            if not secret:
                print(f"secret environment variable is empty: {args.secret_env}",
                      file=sys.stderr)
                return 2
            data = issue_entitlement(
                license_id=args.license_id, expires_at=args.expires_at,
                secret=secret, licensee_id=args.licensee_id,
                distribution_id=args.distribution_id, build_id=args.build_id,
                features=args.feature)
            text = json.dumps(data, indent=2, sort_keys=True)
            if args.output:
                Path(args.output).write_text(text + "\n", encoding="utf-8")
            else:
                print(text)
        elif args.cmd == "send-test":
            token = os.environ.get(args.token_env, "")
            if token:
                os.environ["REFAL2C_TELEMETRY_TOKEN"] = token
            ok = notify(args.component, "test")
            print(json.dumps({"sent": ok, "queued": queue_path().as_posix()}))
            return 0 if ok else 3
        elif args.cmd == "flush-queue":
            print(json.dumps({"sent": flush_queue()}))
        return 0
    except LicenseError as exc:
        print(f"license_guard: {exc}", file=sys.stderr)
        return 4


if __name__ == "__main__":
    raise SystemExit(_main())
