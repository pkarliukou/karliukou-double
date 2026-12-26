#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Stamp a distribution copy of the refal2c / PCC lineup.

The tool copies a source tree to a fresh destination, writes the guardian
identity (build / distribution / recipient) into the ``__GUARDIAN_...__``
placeholders wherever they occur in text files, and generates
``BUILD_MANIFEST.json`` with the SHA-256 of every shipped file.

It never modifies the source tree.  Mutable artefacts (``*.log``,
``log.jsonl``, ``__pycache__``, ``*.pyc``) are not copied; the manifest
excludes the same names so that later program logs do not look like
tampering.

Examples
--------
Public stamped copy (no licence gate, no telemetry)::

    python3 stamp_distribution.py --src bench/refal2c --dst /tmp/refal2c-public \
        --build-id 2026.12.26-public --recipient-id public

Licensed copy for one recipient, with the notification endpoint that the
recipient accepted in the licence terms::

    REFAL2C_TELEMETRY_TOKEN=... python3 stamp_distribution.py \
        --src bench/refal2c --dst /tmp/refal2c-licensee42 \
        --build-id 2026.12.26-rel1 --distribution-id rel1 \
        --recipient-id licensee42 --licensee-id licensee42 \
        --license-required \
        --telemetry-endpoint https://guardian.example.invalid/event \
        --registry ~/guardian-registry.jsonl

Note: a telemetry token written into a distributed copy can be read by its
holder.  Treat it as a routing label for your receiver, not as a secret.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import sys
from datetime import datetime, timezone
from pathlib import Path

MANIFEST_NAME = "BUILD_MANIFEST.json"
MANIFEST_SCHEMA = "refal2c-guardian-manifest/v1"
PRODUCT_NAME = "refal2c-lineup"
PRODUCT_VERSION = "2026.12.guardian1"

TEXT_SUFFIXES = {
    ".py", ".md", ".txt", ".json", ".sh", ".html", ".htm", ".c", ".h",
    ".cpp", ".cc", ".go", ".ref", ".yml", ".yaml", ".toml", ".cfg", ".ini",
}
_EXCLUDED_DIRS = {"__pycache__", ".git"}
_EXCLUDED_NAMES = {MANIFEST_NAME, "log.jsonl"}
_SAFE_ID_RE = re.compile(r"[^A-Za-z0-9_@.:+\-]+")


def clean_id(value, fallback, limit=128) -> str:
    text = _SAFE_ID_RE.sub("_", str(value or "")).strip("._-")
    return (text or fallback)[:limit]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _ignore(_dirpath, names):
    ignored = []
    for name in names:
        if name in _EXCLUDED_DIRS or name in _EXCLUDED_NAMES:
            ignored.append(name)
        elif name.endswith((".pyc", ".log")):
            ignored.append(name)
    return ignored


def _is_manifest_file(rel: Path) -> bool:
    if any(part in _EXCLUDED_DIRS for part in rel.parts):
        return True
    if rel.name in _EXCLUDED_NAMES:
        return True
    return rel.suffix in {".pyc", ".log"}


def write_manifest(root: Path, identity: dict) -> Path:
    files = {}
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(root)
        if _is_manifest_file(rel):
            continue
        files[rel.as_posix()] = sha256_file(path)
    manifest = {
        "schema": MANIFEST_SCHEMA,
        "product": PRODUCT_NAME,
        "version": PRODUCT_VERSION,
        "created_at": datetime.now(timezone.utc).isoformat(),
        **identity,
        "files": files,
    }
    out = root / MANIFEST_NAME
    out.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n",
                   encoding="utf-8")
    return out


def verify_tree(root: Path) -> dict:
    root = Path(root).resolve()
    manifest_path = root / MANIFEST_NAME
    if not manifest_path.is_file():
        return {"status": "absent", "ok": True, "checked": 0,
                "missing": [], "changed": [], "extra": []}
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    expected = manifest.get("files", {})
    actual = {}
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        rel = path.relative_to(root)
        if _is_manifest_file(rel):
            continue
        actual[rel.as_posix()] = sha256_file(path)
    missing = sorted(set(expected) - set(actual))
    changed = sorted(k for k in expected.keys() & actual.keys()
                     if expected[k] != actual[k])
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


def stamp_tree(src: Path, dst: Path, identity: dict, telemetry_endpoint="",
               telemetry_token="", force=False, registry="") -> dict:
    src = Path(src).resolve()
    dst = Path(dst).resolve()
    if not src.is_dir():
        raise SystemExit(f"source directory not found: {src}")
    if src == dst:
        raise SystemExit("source and destination must differ")
    if dst.exists():
        if dst == Path("/") or dst == Path.home():
            raise SystemExit("refusing to replace a system/home directory")
        if not force:
            raise SystemExit(f"destination exists (use --force): {dst}")
        shutil.rmtree(dst)

    shutil.copytree(src, dst, ignore=_ignore)

    replacements = {
        "__GUARDIAN_BUILD_ID__": identity["build_id"],
        "__GUARDIAN_DISTRIBUTION_ID__": identity["distribution_id"],
        "__GUARDIAN_RECIPIENT_ID__": identity["recipient_id"],
        "__GUARDIAN_LICENSEE_ID__": identity["licensee_id"],
        "__GUARDIAN_TELEMETRY_ENDPOINT__": telemetry_endpoint,
        "__GUARDIAN_TELEMETRY_TOKEN__": telemetry_token,
        "__GUARDIAN_LICENSE_REQUIRED__": "True" if identity["license_required"] else "False",
    }
    stamped_files = []
    for path in sorted(dst.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in TEXT_SUFFIXES:
            continue
        if path.name == "stamp_distribution.py":
            # The distributor tool itself contains the placeholder tokens as
            # replacement keys; stamping it would destroy its own mapping.
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError):
            continue
        new = text
        for token, value in replacements.items():
            new = new.replace(token, value)
        if new != text:
            path.write_text(new, encoding="utf-8")
            stamped_files.append(path.relative_to(dst).as_posix())

    manifest_path = write_manifest(dst, identity)
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    summary = {
        "status": "stamped",
        "source": str(src),
        "destination": str(dst),
        "build_id": identity["build_id"],
        "distribution_id": identity["distribution_id"],
        "recipient_id": identity["recipient_id"],
        "licensee_id": identity["licensee_id"],
        "license_required": identity["license_required"],
        "telemetry_endpoint_configured": bool(telemetry_endpoint),
        "stamped_files": stamped_files,
        "manifest": str(manifest_path),
        "manifest_sha256": sha256_file(manifest_path),
        "files": len(manifest["files"]),
    }
    if registry:
        reg = Path(registry).expanduser()
        reg.parent.mkdir(parents=True, exist_ok=True)
        with open(reg, "a", encoding="utf-8") as fh:
            fh.write(json.dumps(summary, sort_keys=True) + "\n")
        summary["registry"] = str(reg)
    return summary


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(prog="stamp_distribution")
    parser.add_argument("--src", required=True)
    parser.add_argument("--dst", required=True)
    parser.add_argument("--build-id", default="")
    parser.add_argument("--distribution-id", default="public")
    parser.add_argument("--recipient-id", default="public")
    parser.add_argument("--licensee-id", default="")
    parser.add_argument("--telemetry-endpoint", default="")
    parser.add_argument("--telemetry-token-env", default="REFAL2C_TELEMETRY_TOKEN")
    parser.add_argument("--license-required", action="store_true")
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--registry", default="")
    args = parser.parse_args(argv)

    endpoint = args.telemetry_endpoint.strip()
    if endpoint and not endpoint.startswith(("https://", "http://")):
        print("telemetry endpoint must start with https:// or http://", file=sys.stderr)
        return 2
    if any(ch.isspace() for ch in endpoint):
        print("telemetry endpoint must not contain whitespace", file=sys.stderr)
        return 2
    token = os.environ.get(args.telemetry_token_env, "") if endpoint else ""

    identity = {
        "build_id": clean_id(args.build_id, "unregistered-build"),
        "distribution_id": clean_id(args.distribution_id, "public"),
        "recipient_id": clean_id(args.recipient_id, "public"),
        "licensee_id": clean_id(args.licensee_id, ""),
        "license_required": bool(args.license_required),
    }
    # clean_id("") with an empty fallback returns "" by design above for
    # licensee, but keep the public identity fields explicit:
    identity["licensee_id"] = _SAFE_ID_RE.sub("_", args.licensee_id).strip("._-")[:128]
    try:
        summary = stamp_tree(Path(args.src), Path(args.dst), identity,
                             telemetry_endpoint=endpoint, telemetry_token=token,
                             force=args.force, registry=args.registry)
    except SystemExit as exc:
        print(f"stamp_distribution: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(summary, indent=2, sort_keys=True))
    return 0 if verify_tree(Path(args.dst))["ok"] else 4


if __name__ == "__main__":
    raise SystemExit(main())
