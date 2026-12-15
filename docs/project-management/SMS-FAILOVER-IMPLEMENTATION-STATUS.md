# SMS Failover — Re-established Implementation Status

> **Direct-only supersedes this acquisition design.** This is dated scope or evidence. New builds use Direct-16, while SIM800L remains for alarm SMS. Follow the current project state and qualification guide before applying any legacy step. Use the [current Direct-16 guide](../current/DIRECT-16-DS18B20.md).

Status date: 2026-12-02  
Integration branch: `fix/sms-failover-rebase-main-2026-12`  
Base: current `main` at `fff468b389c27dcf7731b32cc1dca5f331cc3ec3` (BIO-EMS 0.20.1)  
Replacement PR: [#330](https://github.com/elsheikh78/Bio-EMS/pull/330) (Draft). Supersedes the stale-base implementation branch used by PR #325, now closed.

## Intended behavior

- Main ESP32-S3 evaluates configured Warning/Critical alarms locally from authenticated, verified, applied configuration.
- SIM800L sends SMS only after all enabled Main-to-Platform paths fail authenticated application-level exchange for the configured outage delay (currently 300 seconds).
- Acquisition and local alarm evaluation continue during Platform outage.
- Per-recipient idempotency is durable. Ambiguous modem submission remains `SUBMISSION_UNKNOWN`; no blind retry is allowed.
- `MODEM_ACCEPTED` means modem/network acceptance, not proof of handset delivery.
- If Main itself is powered off, its modem cannot transmit; Platform heartbeat monitoring detects STALE/OFFLINE and sends Platform-side notifications.

## Rebase and porting

The integration branch was created from the current merged `main`, not from the stale PR #325 head. The feature changes were selectively ported across Backend, migrations, controller runtime, notifications, pairing, Frontend, Main firmware, Windows installer staging and Hardware Tester. Files whose changes overlapped current hardware decisions were deliberately not copied wholesale; current `main` remains authoritative for hardware documentation and wiring.

Preserved hardware decisions include the cancellation of LS1 and the HW-519 RS485 interface VCC supply from ESP32 3.3V. No Cloudflare resource or unrelated project was changed.

## Defects addressed in this integration branch

1. **UTF-8 chunk boundary defect:** configuration delivery now slices the serialized bundle as UTF-8 bytes, aligns chunk ends to code-point boundaries, and rejects offsets that begin inside a multi-byte character. Added a regression test using a non-ASCII controller identity.
2. **Stale alarm-state restoration:** persisted alarm state is restored only when its integral configuration revision matches the currently applied revision. State from an older revision is discarded rather than reactivated under new thresholds. Added a host-compiled C regression test.
3. **SMS journal integrity:** each record is sealed with SHA-256 over canonical record JSON excluding the integrity field. Reads verify the digest; valid JSON with modified fields fails closed. Added a host-compiled corruption test.
4. **Alert/recovery race and reboot durability:** recovery jobs retain their parent-alert key and recipient identity. If the parent is still QUEUED/SUBMITTING, the recovery remains pending and is reconsidered after the parent state changes; it is sent only after that same recipient's parent reaches MODEM_ACCEPTED. Missing, mismatched, NOT_SUBMITTED, SUBMISSION_UNKNOWN, CANCELLED or exhausted parent/recovery records are terminally cancelled and their phone/message payloads scrubbed. Platform recovery also cancels pending recovery jobs.
5. **Legacy journal compatibility:** pre-pilot.12 journal records do not satisfy the integrity and persisted-recovery-payload schema. Pilot.12 fails closed on those records and does not delete or silently re-seal them. Any existing controller must preserve and audit its journal; an approved migration/reset procedure is required before field upgrade.
6. **Dead volatile simulation service:** removed the unused `LocalEmergencySmsService` and its test; it was not connected to the production runtime and its in-memory deduplication could be mistaken for durable Main delivery.
7. **Journal concurrency and allocation safety:** all public journal operations are serialized with a FreeRTOS mutex, including scans and record-count updates. Record creation, payload replacement and attempt-counter updates fail closed if cJSON allocation/replacement fails; a recovery idempotency key cannot be rebound to a different parent or recipient.
8. **Recovery retry pressure:** recovery retries are bounded and use exponential backoff (5s, 10s, 20s, then capped at 60s); queue saturation also enters backoff. Scheduling state shared with Platform transitions is atomic.

## Component identities on this branch

| Component | Branch identity | Notes |
|---|---|---|
| Product | 0.20.1 baseline | New product release version is intentionally not selected before HQT-5 |
| Main ESP32-S3 | 0.1.0-pilot.12 | New candidate firmware identity |
| Nano | 0.1.0-bench.2 | No version change |
| Hardware Tester | 0.7.3 | HQT-5 / 25-step manual qualification plan |

## Verification status

- The integration branch contains new host tests for alarm-state revision isolation and SMS journal SHA-256 integrity, plus the UTF-8 delivery regression test and HQT-5 plan tests.
- GitHub Actions were triggered on successive corrective commits; the latest exact-head matrix must complete before merge. At the last check the latest seven workflow groups were queued with no completed jobs/runner assignment. Do not infer success from stale PR #325 or intermediate branch-head checks.
- Firmware build, Windows Setup build, Hardware Tester build, typecheck, lint, formatting, docs integrity and test suites must all pass on the exact new PR head.
- Physical HQT-5 has not been performed. Main + SIM800L + SIM-D4 bench qualification remains a hard gate before merge/release.
- No tag, release publication, production deployment or device flashing was performed.

## HQT-5 physical acceptance

HQT-5 is manual hardware acceptance, not a host simulation. It covers the 25 staged scenarios including:
- Main identity and power rails, SIM800L burst current and 4V rail stability
- Warning/Critical thresholds, eligibility and configured delays
- No SMS while any authenticated Platform path is available
- Failover only after all enabled paths are unavailable for 300 seconds
- Alert/recovery ordering, including recovery deferral while the parent alert is QUEUED/SUBMITTING, release only after MODEM_ACCEPTED, terminal suppression/scrubbing otherwise, and bounded retry backoff
- Modem accepted vs ambiguous/unknown submission and handset receipt
- Reboot deduplication and journal integrity/capacity fail-closed behavior
- Platform-side Main STALE/OFFLINE and ONLINE recovery
- RS485, storage, clock, full population and endurance requirements

Retain serial logs, timestamps, firmware/tester versions, power measurements, modem references and independent handset evidence. A CI pass or `gsmtest` does not pass HQT-5.

## Release constraints

- Keep product release version selection deferred until HQT-5 and final review.
- Rebuild all release artifacts from one approved commit after the hardware gate.
- Do not merge, tag, publish or deploy until the owner explicitly approves the transition.
