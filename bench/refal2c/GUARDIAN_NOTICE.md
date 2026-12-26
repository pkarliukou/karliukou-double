# Guardian notice — provenance, licence gate and notifications

Copyright © 2026 Pavel Karliukou (Корлюков Павел Николаевич).

This notice describes the transparent protection layer added to the
refal2c / PCC judge lineup. It does **not** change the licences of the
underlying work: in the `karliukou-double` repository code remains under
Apache License 2.0 (area A), research documents under CC BY 4.0 (area B),
and legacy third-party materials remain under their owners' terms
(area C). See `LICENSE-POLICY.md` in that repository.

## What a stamped distribution contains

`stamp_distribution.py` produces a copy of the lineup in which:

1. `license_guard.py` carries a build ID, distribution ID, recipient ID and
   licensee ID instead of the `__GUARDIAN_...__` placeholders;
2. generated C / C++ / Go files carry the same identity in a header comment;
3. `BUILD_MANIFEST.json` contains the SHA-256 of every shipped file, so a
   modified copy is detectable with `license_guard.py verify-manifest`;
4. optionally, a licensed build refuses to run without a valid entitlement
   file (`REFAL2C_LICENSE_FILE`), and prints a clear licence message;
5. optionally, a build configured by its distributor sends a minimal
   `start` / `generate` event (identity + event name only) to the configured
   HTTPS endpoint and logs a `GUARDIAN-EVENT ...` line on the receiver.

## What is never sent

Guardian events contain no source code, no file names or paths, no program
inputs or outputs, and no free-form user text. Only the allow-listed fields
in `license_guard.event_payload` are used.

## Switches

* `REFAL2C_NO_TELEMETRY=1` disables notification sending.
* Public builds are stamped without a telemetry endpoint by default, so
  they send nothing.
* `REFAL2C_GUARDIAN_ALLOW_MANIFEST_MISMATCH=1` bypasses manifest checking
  for local development only.

## Honest limits

A person who controls the machine can delete the guard from an open copy.
The manifest and licence gate are therefore provenance and accountability
mechanisms for cooperating deployments, plus a speed bump against casual
unauthorised redistribution — not absolute copy protection. If strong
control is ever required, keep the valuable part server-side and distribute
only signed entitlements to run it.
