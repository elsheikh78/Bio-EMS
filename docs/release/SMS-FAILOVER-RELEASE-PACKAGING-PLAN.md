# BIO-EMS SMS Failover — Release Packaging and Acceptance Plan

> **Direct-only supersedes this acquisition design.** This is dated scope or evidence. New builds use Direct-16, while SIM800L remains for alarm SMS. Follow the current project state and qualification guide before applying any legacy step. Use the [current Direct-16 guide](../current/DIRECT-16-DS18B20.md).

Status date: 2026-12-02  
Integration branch: `fix/sms-failover-rebase-main-2026-12`  
Base: `main` commit `fff468b389c27dcf7731b32cc1dca5f331cc3ec3`  
Product release version: **not selected** — decide only after HQT-5 and final review.

## 1. Release principle

CI success is necessary but not release approval. Physical HQT-5, artifact provenance, version consistency, signatures and independent handset receipt must be recorded before a release is approved. All distributables must be built from one exact approved source commit.

## 2. Required component inventory

| Component | Required candidate output | Required verification |
|---|---|---|
| Backend | Production backend build/package and migrations | Tests, typecheck, migration compatibility and deployment smoke |
| System Owner UI | Production frontend build (or containing Platform package) | Build and smoke against matching Backend |
| Client Viewer UI | Production frontend build (or containing Platform package) | Build and smoke against matching Backend |
| Windows Manufacturer/Server | Signed offline Setup EXE | Signature, clean install, health, Repair, upgrade and recovery |
| Windows Client | Client installer/update package if independently distributed | Install/update and version check |
| Main ESP32-S3 | Pilot firmware package and manifest | ESP-IDF build, source SHA, offsets and segment SHA-256 |
| SIM-D4 Nano | Firmware package and manifest | Board target, checksum and bench verification |
| Hardware Tester | Windows EXE/package 0.7.3 | Launch, test suite, HQT-5 procedure and report smoke |
| Documentation | Operation, install, recovery and HQT-5 guides | Docs integrity and version consistency |
| Unified release bundle | ZIP/directory plus machine-readable manifest | Contents, SHA-256, signatures and exact source provenance |

The Company Cloudflare Viewer is outside this SMS Failover control plane and was not changed by this task. Do not add unrelated Cloudflare resources to this release.

## 3. Version rules

- Main candidate firmware: `0.1.0-pilot.12`.
- Hardware Tester candidate: `0.7.3`, HQT-5 / 25 steps.
- Nano remains `0.1.0-bench.2`.
- Product release version remains undecided. Do not assign a new product version or create a tag until HQT-5 passes and final scope is approved.
- Keep Pilot, Production and bench-only artifacts explicitly distinguished.

## 4. Exact-commit packaging sequence

1. Complete review and HQT-5 physical acceptance.
2. Select product release version and exact source commit.
3. Run the full CI matrix on that exact commit.
4. Build Backend and both UI outputs through the governed release path.
5. Build signed Windows Setup and any separately distributed Windows Client package.
6. Build Main and Nano firmware packages; verify manifest provenance and segment checksums.
7. Build Hardware Tester 0.7.3 and verify the frozen HQT-5 plan.
8. Collect current install, operation, recovery and hardware qualification documentation.
9. Assemble the unified release bundle and manifest.
10. Verify versions, artifact names, file sizes, SHA-256, signature status and embedded firmware identity.
11. Run clean install, Repair, upgrade and recovery smoke tests using the assembled artifacts.
12. Obtain explicit release approval; only then perform the separately authorized merge, tag, publication and deployment.

## 5. Manifest minimum fields

- Product version and release state: candidate / accepted / published
- Full source commit SHA, branch and tag (if approved)
- Workflow names, run IDs and artifact identifiers
- Component name, component version, filename and target
- File size and SHA-256
- Digital signature status, signer identity and certificate thumbprint where applicable
- Firmware target and Pilot/Production/bench classification
- Database migration range and compatibility notes
- Minimum supported previous version and upgrade/rollback notes
- HQT-5 record reference, tester version, date, operator and outcome
- Known limitations and release notes

## 6. Journal upgrade compatibility

Pilot.12 refuses to open legacy pilot.11 journal records that lack \`integrity_sha256\`. It does not delete or automatically re-seal them because their historical contents cannot be authenticated retroactively. Before upgrading any controller with an existing SMS journal, preserve the journal, perform an approved audit/migration, and test the exact upgrade path. A fresh empty bench journal is acceptable for initial HQT-5 qualification but does not prove field-upgrade compatibility.

## 7. HQT-5 hard gate

Execute HQT-5 on the actual Main + SIM800L + SIM-D4 configuration. At minimum verify:
- Correct Warning/Critical evaluation and configured delays
- No SMS while an authenticated Platform application acknowledgement is available
- Failover only after all enabled Platform paths fail for the configured outage delay
- Recovery ordering when the parent alert is QUEUED/SUBMITTING: defer the recovery until the same recipient's parent is MODEM_ACCEPTED; verify reboot reconciliation, terminal cancellation and payload scrubbing for missing/mismatched/NOT_SUBMITTED/SUBMISSION_UNKNOWN parents
- Bounded exponential recovery retry backoff, including queue-pressure behavior; no immediate retry loop
- Journal serialization under concurrent Platform/Main and SMS-worker access, plus fail-closed allocation/update handling
- No recovery SMS for a parent that ends NOT_SUBMITTED or SUBMISSION_UNKNOWN
- No blind retry after ambiguous CMGS outcome
- Reboot deduplication, durable pending-recovery replay/cancellation, legacy journal rejection, and SD journal integrity/capacity fail-closed behavior
- Platform Main STALE/OFFLINE and ONLINE recovery notifications
- Actual handset receipt independently of MODEM_ACCEPTED; verify phone/message payloads are scrubbed after terminal journal outcomes
- SIM registration/coverage, antenna, SIM credit and SIM800L transmit-rail transient stability

Record board serials, firmware versions, tester version, wiring/power configuration, raw serial evidence, UTC, modem references and handset evidence. CI and host simulation cannot replace this gate.

## 8. Explicit non-authorization

- Do not merge or publish the candidate solely because CI passes.
- Do not flash the candidate to a field controller before HQT-5 and explicit authorization.
- Do not modify Cloudflare resources, the Company Cloudflare Viewer, unrelated projects or hardware wiring documentation as part of release packaging.
- Do not hand-edit binaries or manifests after build; source or packaging changes require a new commit and affected verification.
- Do not claim handset delivery from MODEM_ACCEPTED.
