# BIO-EMS Direct-only post-change audit

**Scope:** BIO-EMS 0.22.0 engineering candidate on
[PR #334](https://github.com/elsheikh78/Bio-EMS/pull/334), Main ESP32-S3
pilot.15 and Hardware Tester 0.9.0. Initial audit input was PR head
`2dcdae07f155c4cf138d30c056ded3f696c18c85`, tree
`00a22a62db83b4eb79694ea7872c1e9e6c8c2092`.
The report distinguishes the reviewed baseline, corrective changes and
outstanding acceptance. It is not a penetration test, production approval or
site validation. It describes source; no commissioned unit was altered.

## What was audited

| Area | Review boundary |
| --- | --- |
| Firmware | ESP32-S3 build inputs, UART framing/readiness, Direct probe map/ROM/CRC, binding ownership, Wi-Fi/W5500, storage/time, SIM800L and separate maintenance image. |
| Hardware Tester | Main/isolated QC target and pin distinction, serial parsing and fault scoring, report archives, flash offsets/manifest, Windows package contents. |
| Installed Platform | Owner-only installation, Direct mapping validation, draft/version activation, serial provisioner, Client Setup clean install/Repair/backup boundaries, separation of Manufacturer tools. |
| Monitoring | Ordinary telemetry consumers, Influx/SQLite bounds, historical reports and migrations, Company Worker, customer Viewer and both mobile clients. No cloud deployment. |
| Release, security and docs | Exact source/build IDs, package hashes and Pilot signing, vendor dependencies, registry audit, active instructions versus previous configurations. |

## Findings and dispositions

| ID | Priority | Finding | Required disposition / verification |
| --- | --- | --- | --- |
| D01 | Release blocker | Existing or ambiguous controller state could reach serial configuration writes; a same-version database binding could also mark a changed map active without receipt from the board. | Refuse before writes unless the intended board reports valid unbound Direct status. Require fresh hardware confirmation of UID, binding and applicable exact revision/checksum. No database-only recovery or implicit rebind. |
| D02 | High | Client signing/manifest verification did not by itself enforce the same protected flash layout as Tester. | Require exact offsets and bounds before a Client write and test rejection before invoking the tool. |
| D03 | Release blocker | Changing a binding while old pending storage remains can block fresh health/replay or mix old ownership with new configuration. | Preserve old site data; fail closed on ambiguous archived history. Follow the explicit cutover procedure, not automatic erase or relabeling. |
| D04 | High | Clean install omitted retired payloads, but in-place Repair could leave old auxiliary firmware and programmer files. Repair also omitted the TLS certificate path from the provisioner service definition. | Require a byte-verified rollback copy before removing only the listed owned paths; retained SQLite/Influx and identity stay untouched. Verify HTTPS and the provisioner certificate path after Repair. |
| D05 | Medium | Older wiring, build commands, formats and outage notes contradicted Direct-only. | Current README, Arabic quick start, provisioning/release/storage guides and qualification refer to Direct. Dated wiring/BOM retained only as labelled evidence; do not build from it. |
| D06 | Production hold | Registry scan found platform and mobile advisories on the audit input. | Compatible backend/frontend fixes bring those two registry scans to zero. Remaining mobile findings require supported SDK upgrade and reachability review. This is an open production gate, not proof of exploitability. [Dependency evidence](DEPENDENCIES.md). |
| D07 | Release blocker | [Audited Windows Repair run](https://github.com/elsheikh78/Bio-EMS/actions/runs/49630593408) rolled back as designed: its obsolete auxiliary health probe marked the still-running Direct provisioner unhealthy. | Replace the obsolete gate with authenticated Direct provisioner status and installed, source-matched ESP32-S3 image hash verification. Require the clean-install job to read the actual health evidence. Re-run clean install and Repair before delivery. |

## Verification already recorded for the initial audit input

- Integrated backend TypeScript build and **1,138** tests; frontend typecheck,
  lint and **353** tests; **86** Hardware Tester tests and PDF/JSON/CSV demo smoke.
- Initial exact-head Actions: [CI](https://github.com/elsheikh78/Bio-EMS/actions/runs/49628286385),
  [firmware](https://github.com/elsheikh78/Bio-EMS/actions/runs/49628286572),
  [Hardware Tester](https://github.com/elsheikh78/Bio-EMS/actions/runs/49628286536),
  [Security operations](https://github.com/elsheikh78/Bio-EMS/actions/runs/49628286379),
  [Manufacturer](https://github.com/elsheikh78/Bio-EMS/actions/runs/49628286570).
  These runs do not verify later findings or later binaries.
- Source scan found no active SIM-D4 acquisition driver, Nano flash tool or
  retired commissioning endpoint. Remaining mentions in tests, defensive guards,
  rollback cleanup, migrations and archived documents are deliberate.
- Preserve original historical rows and test reports. The new target is
  ESP32-S3 only. No assumption about the planned classic ESP32 October device.

## Gates to close on the final deliverables

1. Match the exact corrective source tree, firmware used in the Tester and
   Client, signed Pilot installers, test results and artifact hashes.
2. Verify newer Windows Setup and Repair/rollback, including markers for
   obsolete payloads and a preserved data/identity sentinel. Controlled CI
   does not qualify an actual site's pre-existing Windows installation.
3. Bench: one short B1/GPIO1 DS18B20, at least 20 valid readings from the
   same ROM over at least 60 s, zero transport faults; then four with two
   different B1 ROMs, then sixteen and the actual installed cable layout.
4. Verify recovery, storage replay after restart, RTC, network failover,
   modem supply and an authorized handset receipt; verify the exact Owner
   configuration and telemetry on the intended board and Windows machine.
5. Track residual security and deployment approvals. Do not equate a merged
   PR, successful flash, pilot signature or CI result with field acceptance.

[Arabic operator quick start](../../current/DIRECT-ONLY-OPERATOR-AR.md) ·
[Current project state](../../../PROJECT_STATE.md) ·
[Release and recovery](../../current/BUILD-RELEASE-AND-RECOVERY.md)
