# BIO-EMS Project State

Updated 1 December 2026. This file remains the single current-state authority. The 26-November reconciliation and earlier sections below are dated baselines; the latest repository review and exact-head PR status are linked below. Historical sections remain for traceability and must not override the current summary.

## Latest repository and bench status — 1 December 2026

- Audited `main`: `a7c08968ee14e4349923e30d4a8c9a6780fc14b8`.
- Main source baseline after merged PR #319: product `0.20.0`; Main `0.1.0-pilot.11`; Nano `0.1.0-bench.2`; Hardware Tester `0.7.1`; HQT-4 / 21 steps; client migration 37. Latest published product tag remains `v0.20.0`.
- PR #325 is open Draft and unmerged at head `7ca46dbbe084a63cace442ff771d75e20f91111b`; its seven exact-head workflows passed. Its autonomous SIM800L failover and HQT-5 work is candidate-only, not in main.
- PR #324 is open Draft and unmerged. Its CI and Documentation Integrity passed; Tester, Internal Windows Setup and ESP32-S3 package jobs reached artifact upload but failed because GitHub Actions artifact storage quota was exhausted. This is an artifact-storage blocker, not a demonstrated source compile failure.
- PR #323 is closed/unmerged. PRs #319–#322, #316–#318 and #313 are merged as recorded in the linked audit.
- Owner reports that Main and Nano were previously tested individually and passed, and that PS1 was recently measured without load. These are `OWNER-REPORTED — EVIDENCE PENDING`; raw logs, board/firmware identities, measured values, instrument identity and signed reports have not yet been attached. Do not close hardware gates or mark PASS from the report alone.
- The 24 V supply's no-load measurement does not establish loaded rail stability, SIM800L burst capability or full Main + SIM-D4 load capacity. The Main + SIM-D4 integrated assembly and HQT-5 remain unaccepted.
- LS1 remains excluded by owner decision. Preserve the agreed Main RS485 3.3 V supply intent; verify the actual HW-519 R4 logic levels and grounding before connection. W5500 supply/IO compatibility, RTC battery charging path, relay input/contact ratings, final fuses and full-load power budget remain HOLD.
- See [1 December Repository Status and Blocker Review](docs/audit/2026-12-01/REPOSITORY-STATUS-AND-BLOCKER-REVIEW.md) for exact PR/branch states, source findings, open issues, hardware gates and audit limitations.


## Current repository baseline — 26 November 2026

- PR #319 is **MERGED** at `e3da75179feea61f556c4cafcce3c71f2511d768`; its network settings and optional-central-battery policy are source-integrated.
- Current source versions: product `0.20.0`; Main `0.1.0-pilot.11`; Nano `0.1.0-bench.2`; Hardware Tester `0.7.1`; new qualification runs `HQT-4 / 21 steps`; client migration `37`.
- Latest published product tag remains `v0.20.0` (7 September 2026). PR #319 did not publish a new product release or prove a field upgrade.
- The central battery is optional and defaults to NOT FITTED. An HQT-4 NOT FITTED record proves only that the optional path is excluded; it is not an endurance PASS.
- Latest hardware records are the 24-November [Main full-system wiring review](docs/hardware/MAIN-FULL-SYSTEM-WIRING-SCHEDULE-REVIEW-2026-11-24.md) and [Main assembly checkpoint](docs/hardware/MAIN-HARDWARE-ASSEMBLY-CHECKPOINT-2026-11-24.md). Both are engineering review records, not energisation approval.
- The 5-November folded-RS485 Rev 0.2 remains the current four-SIM physical interconnect draft. Initial commissioning remains SIM1 only. No production/pilot hardware revision is released.
- W5500 was identified from owner photos on 25 November as a standard blue W5500 breakout with HR911105A MagJack, 25 MHz crystal, 1117C regulator and 2×5 header. The SPI pin mapping is provisional; board power selection, regulator path and logic-level compatibility remain HOLD.
- Owner decision 26-November: LS1 four-channel level-converter module will NOT be used; remove it from the current Main BOM/schematic/wiring plan. Main HW-519 R4 is intended for direct UART, but its logic-side supply and 3.3 V input/output compatibility must be measured/verified before connection. If incompatible, stop for a separately approved interface solution; do not silently reintroduce LS1. Grounding, CAT6, termination/bias, connector, relay/siren, fuse and measured-load questions remain HOLD.
- Open GitHub work packages: #232 production SYSTEM_OWNER commissioning, #236 password recovery, and #238 installer identity/repair/backup-restore. Open hardware/deployment gates remain listed below.
- The repository-wide reconciliation record is [2026-11-26 Repository Reconciliation Audit](docs/audit/2026-11-26/REPOSITORY-RECONCILIATION-AUDIT.md). It is Phase 1 inventory/status reconciliation, not a line-by-line code certification.





## Main full-system wiring schedule consolidated — 24 November 2026

A consolidated English Word working document was prepared in the conversation:
`BIO-EMS_MAIN_Full_System_Wiring_Schedule_Rev0.3_DRAFT.docx`.
Its repository-readable engineering record is [MAIN full-system wiring schedule and review checkpoint](docs/hardware/MAIN-FULL-SYSTEM-WIRING-SCHEDULE-REVIEW-2026-11-24.md).

**Status: ENGINEERING REVIEW DRAFT — NOT RELEASED FOR ENERGISING.** The record consolidates the 5 November Rev 0.2 folded-RS485 design, the 24 November component checkpoint, and the retained peripheral pin schedule. It does not qualify the actual wiring or close any hardware acceptance gate. Initial SIM commissioning remains SIM1 only. No firmware, software, GPIO, protocol, or platform changes are authorized.

The review checkpoint explicitly records unresolved cross-document/interface details rather than silently choosing between them:
- Owner decision 26-November supersedes the older peripheral reference: LS1 is NOT USED and is excluded from the Main BOM and wiring. Intended path is direct ESP32 GPIO17/18 ↔ HW-519 R4 UART, but no connection is authorized until the exact R4 supply and TXD/RXD electrical levels are verified as 3.3 V-compatible. If not compatible, stop and seek an approved alternative; do not assume or re-add a level shifter.
- The 24 November checkpoint records the HW-519 logic-side terminal labels VCC/TXD/RXD/GND and bus-side A+/B−/GND, but does not approve an external bond between bus-side GND and DC GND.
- Relay IN GPIO mapping and 3.3 V compatibility remain unresolved; no GPIO may be guessed.
- W5500 breakout revision and VCC input remain unidentified; no power connection is approved.
- RTC DS3231 V959 backup-cell charging path must be inspected before installing a CR2032.
- R16 physical lug numbering, selector break-before-make behavior, L12/L23/L34 contact truth tables, J1–J4 contact numbering, CAT6 impedance, final termination value, bias/fail-safe network, cable power drop, branch protection, and connector ratings remain HOLD.
- The folded cable contact schedule is proprietary BIO-EMS 24 V wiring, not Ethernet. Label both ends accordingly and verify physical contact numbering with a meter.
- 100 Ω is only a provisional termination candidate if the actual cable datasheet and transceiver design support it; it is not a final approved resistor value. Do not assume 120 Ω automatically.
- Alarm lamps remain removed. The maintained silence switch is in series with the 24 V siren load after relay NO; it silences the siren only and does not cancel the alarm state. Siren current/inrush and relay/switch ratings are still needed before sizing protection or conductors.

The Word schedule is a working aid, not a substitute for the repository source records or physical verification. The generated file was not committed as a binary; the Markdown review record is the version-controlled source of the current findings. The existing assembly checkpoint and folded-bus Rev 0.2 source remain intact.

## Central LiFePO4 four-hour backup design recorded — 6 November 2026

A Rev 0.1 engineering specification records the proposed 8S LiFePO4 pack (25.6 V, 20 Ah), dedicated 29.2 V / 4 A CC/CV charger, battery BMS, regulated 24 V buck-boost path, reverse-blocking dual-source power path, provisional DC protection classes and staged transfer/autonomy tests. See [Central LiFePO4 4-hour backup power design](docs/hardware/MAIN-LIFEPO4-4H-BACKUP-POWER-DESIGN-2026-11-06.md).

**Status: ENGINEERING DRAFT — NOT RELEASED FOR ENERGISING.** The 20 Ah pack is a procurement/design target, not a tested runtime guarantee. The earlier 1.0–1.5 A / 24 V estimate is provisional and must be replaced by a measured full-population load survey. Exact battery/cell/BMS, charger, buck-boost, power-path, fuse, cable and GPIO-supervision models remain unselected. The 240-minute full-load test, seamless transfer, GSM burst test, recharge and thermal tests remain OPEN. Keep S-72-24 as the existing 24 V supply; do not connect the 8S pack directly to it or use its 24 V output as a direct 29.2 V battery charger. AC implementation requires qualified electrical review.

## Physical MAIN + four SIM-D4 wiring design recorded — 5 November 2026

A Rev 0.2 engineering build/test draft records the agreed four-CAT6-home-run **Folded RS485** concept, eight-conductor pin schedule, J1–J4 to X1–X4 mapping, DPST L12/L23/L34 service links, T1–T4 end-termination selection, SIM-D4 A/B bridge and HW-519 tap, Nano/DS18B20 channel wiring, 24 V/5 V power distribution, mechanical zoning, assembly sequence and staged measurement record. See [Folded RS485 build and test design](docs/hardware/MAIN-SIM-FOLDED-RS485-BUILD-AND-TEST-2026-11-05.md).

**Status: DESIGN DRAFT — NOT RELEASED FOR ENERGISING.** The four-SIM physical wiring proposal is documented, not physically qualified. Confirm cable impedance, termination value, bias/fail-safe, HW-519 logic levels, connector ratings/contact numbering, 24 V voltage drop/current, switch truth table, selector break-before-make and full folded-path signal integrity before energising. Mains compartment/protective earth/fusing require qualified review. Initial assembly is SIM1 only; add SIM2–SIM4 progressively after staged tests. Do not mark physical acceptance PASS from this document or CI.

## Admin/Owner network and optional battery — merged PR #319, 1 November 2026

PR [#319](https://github.com/elsheikh78/Bio-EMS/pull/319) is merged at `e3da75179feea61f556c4cafcce3c71f2511d768`. It adds independent customer ADMIN and SYSTEM_OWNER Main network settings, encrypted Wi-Fi credential replacement, revision checks, Wi-Fi trial/rollback and the optional central-battery policy. The battery defaults to NOT FITTED; absent hardware must not generate power/battery incidents. Source baseline: Main pilot.11, Tester 0.7.1, HQT-4 (21 steps), client migration 37. This is source/CI integration, not proof of installed upgrade, live deployment or physical acceptance. See [operation and rollout](docs/current/MAIN-NETWORK-AND-OPTIONAL-BATTERY.md).

## Historical integrated baseline — 31 October 2026 (superseded by merged PR #319)

PR [#316](https://github.com/elsheikh78/Bio-EMS/pull/316) is merged at `95ff1c9b519c49fe23fb3ed721b55e8ed559a444`. Reviewed PR head: `13131fd4b5620c7dcc315eabbd21398d957fcb74`; all **seven** workflows completed successfully. Their distributed Pilot binaries identify CI merge `ff8b6ba53c44e74a46707b5daf99f1b808be72e4`, not a new tagged release or proof of a field upgrade. See [integration receipt](docs/hardware/evidence/MAIN-RESILIENCE-INTEGRATION-2026-10-31.json) and [behavior, limits and rollout](docs/current/MAIN-RESILIENCE-AND-FEATURE-SETTINGS.md).

Historical source baseline at PR #316: product **0.20.0**, Main **0.1.0-pilot.10**, Nano **0.1.0-bench.2**, Tester **0.7.0**, new-run qualification **HQT-3 / 21 steps**. Implemented: Ethernet → Wi-Fi → encrypted BLE fallback, SD write-ahead/replay with duplicate receipts, highest-priority power/storage events, automatic commissioning and System Owner feature controls. The owner UI distinguishes saved/applied revisions; policies retain actor/reason history and reject disabling every path. Platform optional switches cover reports, calibration, notifications, backups and updates; channel/cloud controls retain their own pages.

### Documentation reconciliation — 31 October 2026

Central backup/SD design now reflects pilot.10 supervision inputs, DS3231 support, connection priority, durable replay, bounded NVS transitions and Owner policy controls. Active firmware and Tester instructions align with pilot.10 / 0.7.0 / HQT-3; immutable archives and security checkpoints retain their original dates. See [central backup and SD specification](docs/hardware/MAIN-CENTRAL-BATTERY-AND-SD-2026-10-18.md). The 30-minute complete-load requirement remains unverified; no physical gate below is closed by this documentation review. New Main incidents are local-only, and autonomous GSM fallback remains unimplemented.

### Completed software/build evidence

- Local backend 1116 tests, frontend 359, Tester 78, BLE bridge 3: **1556 tests passed**. Backend/frontend typecheck, lint, formatting and production builds passed; documentation integrity passed.
- Exact-head CI: source quality/cloud gates, documentation integrity, security operations, both firmware layouts, manufacturer tools, standalone Tester and Windows Setup all passed.
- Windows CI: fresh installation/health, public trust, Repair ACL migration, real installed Influx backup/history restore, client update worker, signed offline ADMIN recovery, controlled New Install over an existing installation and final Setup artifact upload passed.
- These are controlled software/CI results. They do not certify the owner's PC, attached USB BLE radio, supply design, battery, card, sensors or BIO EGYPT commissioning. Actual installed versions remain unverified.

### Open tests and follow-up reminders — do not infer PASS from CI

All rows below remain **OPEN** until their evidence is linked. The responsible party is the owner/bench operator, with review against the controlled procedure. Keep raw data, exact package/firmware hashes, board/adapter/card identities, instrument/approved limits, date, operator and a linked retest where applicable.

| ID | State | Remaining check / evidence needed |
| --- | --- | --- |
| HW-01 | NOT TESTED | USB BLE adapter/driver on the actual Windows PC; backend-service account access, unattended reception after Windows restart, disconnect/reconnect and final enclosure range at 5 and 10 m. |
| HW-02 | NOT TESTED | Ethernet cable loss **and application delivery failure**, Wi-Fi loss, fallback to BLE, loss of all three, return of each path and higher-priority recovery. Measure failover latency and acquisition cadence under backlog; zero-delay/fixed-cadence behavior is not established. |
| HW-03 | OPTIONAL — NOT FITTED BY DEFAULT | If central backup is fitted, build/review its circuit for Main plus up to four SIMs; approve BOM, safe low-voltage mains-good/battery-low conditioning, polarity and unused GPIO assignments before enabling supervision. If not fitted, record NOT FITTED and verify supervision remains disabled; inputs remain unknown/not applicable. |
| HW-04 | CONDITIONAL ON OPTIONAL BATTERY FITTED | If fitted, remove main input under full load; measure changeover, rails, resets and continuous operation for at least 30 minutes with Main + four SIMs + sixteen sensors; then restore/recharge and inspect modem burst loading. If not fitted, record NOT FITTED; do not claim endurance PASS. |
| HW-05 | CONDITIONAL ON OPTIONAL BATTERY FITTED | If fitted, verify approved battery-low limit/signal, mains-loss and recovery, false-trigger/debounce behavior and highest-priority event timestamps. If not fitted, power/battery supervision remains disabled and is not tested. Do not invent a battery chemistry/voltage acceptance limit. |
| HW-06 | NOT TESTED | microSD absent, removed, near-full threshold (default 80%), configured queue capacity, full/read-only/write failure, corruption and reinsertion/recovery. Verify CRITICAL alerts and preservation of existing history; no auto-format or silent overwrite. |
| HW-07 | NOT TESTED | Offline samples across Main restart, original UTC timestamps, counts, sample IDs and automatic replay without duplicate database processing. Test loss during send/ack, server restart, live traffic with backlog, and paused replay retaining history. SQLite/Influx/alarm effects are not one cross-store transaction. |
| HW-08 | NOT TESTED | With SD unavailable and all transports lost, retain storage transitions in NVS; include power transitions only when the optional supervised power circuit is fitted. Reboot, reconnect and verify original event sequence/time. Exercise the bounded 24-transition journal and explicit full/write/corruption faults; storage is not unlimited. |
| HW-09 | NOT TESTED ON HARDWARE | Exercise every Main switch and platform switch through System Owner; verify disabled paths, saved/applied revisions, unreachable candidate rollback after 60 seconds, no retry of rejected revision until a new save, concurrent-edit rejection and customer-role denial. Software cases passed; device/installed UI behavior still needs evidence. |
| HW-10 | NOT TESTED | Real configured recipients/providers: highest-priority CRITICAL storage delivery and, only when optional power supervision is fitted, power-event delivery; repeat every five minutes, acknowledgement/recovery cancellation and provider failure/recovery. No immediate platform notification is possible during loss of all host paths. |
| HW-11 | NOT TESTED / FULL POPULATION OPEN | Preserve staged sensor/cable tests at 5/10/intended maximum 20 m, four-hour long RS485/power link, unique SIM addresses 1–4, sixteen-channel mapping, 24-hour selected-population and 48-hour full-population endurance with no unexplained resets/unrecovered faults. Automated Tester acquisition observes one selected Nano/four probes. |
| HW-12 | NOT TESTED / REVIEW REQUIRED | Traceable calibration/accuracy, missing/replaced probe isolation and reference comparisons; commissioned DS3231 retained UTC and historical time after power loss. Earlier limited ESP32/probe evidence does not close the full assembly. |
| DEP-01 | NOT DEPLOYED / NOT VERIFIED | Upgrade the actual client using migration 37 before Main pilot.11; use the matched Tester 0.7.1 / HQT-4 package, configure Wi-Fi fallback, qualify BLE, verify actual package hashes/health and retained data, and test recovery/rollback on the intended Windows machine/second PC. CI installation is not this field result. |
| SITE-01 | NOT COMMISSIONED / NOT ACCEPTED | BIO EGYPT site mapping, placement, population, calibration, roles, provider receipts, training and signed site acceptance; retain site-specific evidence. |

### Required reminder behavior for future project follow-up

Whenever this project resumes for status, testing, a setup/release download, deployment, commissioning or acceptance, read this open-gate table first and remind the owner of the **relevant open IDs**, especially HW-01–HW-10 and DEP-01 before relying on the new features. In release/status answers distinguish merged code, passed CI, installed versions and physical acceptance. Do not say the project is fully tested/ready for operation while these gates are open. Record an owner's completion report as **OWNER-REPORTED — EVIDENCE REVIEW PENDING** until the matching result is reviewed; then update that row with result/date/run/evidence and preserve any previous failure. This project-state reminder rule does not itself create a scheduled background notification.

### Other implementation and production holds

Autonomous Main GSM/SIM800L alarm fallback remains **NOT IMPLEMENTED**, not a failed or passed test; explicit modem diagnostics/SMS remain separate. A dedicated implementation and acceptance package is required before claiming independent alerts during total host-link loss. Long-term ingress receipt retention and transport-dependent polling cadence remain documented operational limits. Production device PKI/mTLS, key custody, NVS/console protection and designated-board recovery/manufacturing qualification remain open; do not activate irreversible eFuses on ordinary test boards. Dependency finding A01 remains open; the latest recorded 28-October scan reported backend production, frontend and mobile/tooling advisories (not a fresh scan). Independently unverified live cloud receipts remain open too.

## Historical integrated security baseline — 29 October 2026

PR #313 is merged at `6e43f7c7822dff9c576ebd4678eaf9740eb7d311`. All nine workflows on reviewed head `acf2b6eaaf0fe47f116f45dfe47d55b787492bbd` passed, including complete Windows Setup install/update/restore/New Install, native certificate rotation/failure recovery, both Main layouts, Tester and mobile workflows. Distributed CI binaries identify the tested PR merge `93c68a6a4a077f089b3aff6e3982a7afe167e462`; these are tested Pilot builds, not a new tagged release or physical acceptance.

Source at that security checkpoint: product 0.20.0, Main pilot.9, Nano bench.2, Tester 0.6.2. Protected D1 deployment and Windows certificate/trust maintenance tools are ready; no remote migration/deployment, live-PC certificate replacement, owner production-key creation or eFuse activation was performed. Each mobile dependency tree retains 3 High/5 Low affected Expo-tooling entries. Full device PKI/mTLS, NVS/console security policy, key custody and designated-board recovery/manufacturing acceptance remain open. See [integration evidence](docs/security/evidence/SECURITY-INTEGRATION-2026-10-29.json) and [execution guide](docs/security/SECURITY-OPERATIONS-AR.md).

## Historical closure and remaining gates — 31 October 2026 (superseded by later source baseline)

| Finding / gate | Current evidence and status |
| --- | --- |
| Customer login throttling and credential-change session invalidation | Fixed in source and merged through PR #313. |
| Company cookie revocation after logout and key binding | Fixed in source and merged; migration 0003 must precede the matching Worker. |
| Backend/frontend/company-cloud dependency findings | Recorded all-dependency scans at the reviewed security head report zero affected entries; this is a dated scan result. |
| Main TLS endpoint identity | Implemented in pilot.9 with certificate preflight; live certificate/trust rollout remains installation-specific. |
| Windows certificate rotation/recovery and guarded D1 deployment | Tools merged and CI verified; readiness is separate from live execution. |
| Mobile dependency findings | Each app retains 3 High / 5 Low Expo-tooling affected entries at the reviewed baseline. |
| Production device protection | Per-device PKI/mTLS, NVS/console policy, production keys/custody and physical protection/recovery acceptance remain open. |
| Cloudflare execution | Owner reported successful PowerShell steps in the project conversation. Exact migration/deployment receipt, deployed Worker version and post-deployment session tests have not been independently inspected in this review. |
| Physical / installed-system acceptance | Requires installation-specific and designated-board evidence; source integration and CI do not close it. |

PR #314 merged the integration-status documentation. The earlier statement that no remote operation was performed describes the repository audit/automation boundary; it does not negate the owner's later reported execution. Do not mark live migration or deployment independently verified without matching receipts and live checks.

## Exact source and release boundary at 31 October 2026 (historical)

| Item | Reviewed state |
| --- | --- |
| Main resilience source integration | `95ff1c9b519c49fe23fb3ed721b55e8ed559a444`, PR #316 |
| Security code integration | `6e43f7c7822dff9c576ebd4678eaf9740eb7d311`, PR #313 |
| Historical audit integration | `c8d4e4f7b4a19bcc63472f8f706bc708122aa6de` |
| Historical audit candidate | `d151b1f3aba42e4c5d0ad0b34696c71db2cb7cfc`, PR #311, open at audit |
| Product source / backend / release manifest | `0.20.0` |
| Latest published tagged source release | `v0.20.0`, published 7 September 2026; not a release of the merged October changes |
| Hardware Tester at 31-Oct PR #316 baseline | `0.7.0` (historical; current 0.7.1 via PR #319) |
| Main / Nano operating firmware at 31-Oct PR #316 baseline | `0.1.0-pilot.10` / `0.1.0-bench.2` (historical; current Main pilot.11) |
| Company / customer mobile app source | Separate apps, each `0.1.0` |
| Current installed binaries / matching live Worker | Not inspected in this audit |

The documentation audit was based on candidate `d151b1f` before integration. PR #311 and #312 are now merged; no binary publication/deployment/physical acceptance follows automatically. Security remediation is integrated through PR #313; the checkpoints above retain their earlier source/deployment boundaries. PR #316's migration 36 and pilot.10/Tester 0.7.0 values are historical; current Main/Tester versions and migration 37 are recorded in the 26-November baseline at the top of this file.

## Historical audit baseline — 28 October 2026 (superseded for remediated source findings)

Backend: 1091 tests; frontend: 354; company cloud: 27; customer mobile: 3; company mobile: 3; standalone Tester: 73. Total: **1551 routine tests**, all passed. Backend/frontend typecheck, lint, formatting and build; cloud build/dry-run; both Expo typechecks/exports; Tester report smoke; C queue and peripheral protocol host suites passed. Two additional isolated audit probes reproduced the customer authentication findings. Host runtime was Node 24.22.1/npm 11.9.0; normal backend/frontend CI specifies Node 22.

At that audit baseline, dependency scans reported Critical/High findings, and isolated probes reproduced missing customer login throttling and credential-change token invalidation. See the preserved [audit findings](docs/audit/2026-10-28/FINDINGS.md) and [dependency evidence](docs/audit/2026-10-28/DEPENDENCIES.md). These are historical findings, not a claim that the same defects remain in current main. PR #313 merged the customer-authentication and company-session fixes; its recorded backend/frontend/company-cloud all-dependency scans report zero affected entries. The nine final workflows passed. Mobile Expo-tooling advisories and production/deployment/hardware gates remain open as stated in the current summary. A successful build does not certify the installed or live system.

## Hardware responsibility and implemented limits at PR #316 baseline (historical HQT-3)

At the PR #316 baseline, new hardware qualification belonged to standalone Tester 0.7.0; current new runs use Tester 0.7.1 / HQT-4. System Owner retains installation configuration, discovery, provisioning and device binding. Hardware Lab UI is removed; former write endpoints return HTTP 410; authenticated historical GETs and old database rows remain. There is no automatic historical database migration into Tester.

Tester includes isolated QC flash, separate operating firmware flash and a 21-step qualification checklist; the current revision is HQT-4 (PR #319), while HQT-3 remains historical. Nano classic uses 57600 for upload; new bootloader uses 115200; QC runtime uses 115200. Operating Main/Nano bus uses 9600 8N1. Main has **one shared RS485 bus and up to four unique Nano addresses**, four channels each. The automated integrated scope observes **one selected Nano/four probes**. Independent full-population evidence is still required for sixteen probes.

SD buffering/replay, RTC commissioning/retention and explicit GSM diagnostic/SMS commands exist in firmware. Autonomous controller GSM alarm fallback is **not implemented**. Power rail limits must come from the approved design/component specification; Tester does not supply a universally approved power tolerance. Device PKI/mTLS, Secure Boot, Flash Encryption and final commercial protection remain deferred requirements rather than proven production controls.

## Field, deployment and acceptance evidence

BIO EGYPT remains **NOT COMMISSIONED / NOT ACCEPTED**. No physical bench is connected to this audit. Actual 20 m bus/power behavior, calibration, 24/48-hour populated endurance, full-load central backup, storage retention and actual SMS receipt require recorded tests. Clean Windows reboot/repair/upgrade/restore/rollback and second-PC qualification require their own evidence. Source builds and prior installer CI are not current physical acceptance.

Historical evidence is retained without extension: the 14 October Viewer deployment observation and 22 October company Android pilot result remain dated records. They do not prove current Worker deployment, all admin actions, native iOS acceptance or customer background alarm delivery. Customer mobile foreground monitoring is implemented; native background remote push is not.

## Current navigation

- [Audit scope, evidence and results](docs/audit/2026-10-28/README.md)
- [Current implementation guides](docs/current/README.md)
- [Approved execution plan](IMPLEMENTATION_PLAN.md), [risks](RISK_REGISTER.md)
- [Hardware/firmware boundary](docs/current/HARDWARE-AND-FIRMWARE.md), [qualification gates](docs/current/QUALIFICATION-AND-ACCEPTANCE.md)

Status changes require exact source/build identifiers and explicit evidence. Historical merge, provider and commissioning results are never inherited by a newer binary automatically.

## Historical implementation checkpoints — not current status

The following text preserves what was known at each checkpoint. Phrases such as “unmerged”, “being retried”, “blocked on authentication” or older firmware/tester versions apply only to that dated checkpoint. Current merged status and final successful CI are stated above; no live deployment or hardware acceptance is inferred from these historical entries.

### Historical checkpoint: Security operations checkpoint before integration — 29 October 2026

All native CI on prior head 6861784 passed, including Windows Setup. The subsequent source candidate adds guarded D1 backup/migration/deployment from PowerShell, transactional Windows TLS activation/recovery, an owner-side signing-key preparation tool, and a separately built Main A/B USB-maintenance profile. Normal Main becomes pilot.9 and Tester 0.6.2; ordinary packages remain single-app. First-boot A/B confirmation has a 180-second deadline and explicit operator acceptance. CI on 0bd43ac verified both ESP-IDF profiles, native Windows certificate activation/failure recovery, backend/frontend/cloud, both mobile builds, Tester and documentation. Windows Setup encountered a vendor transport reset and is being retried; the follow-up adds bounded verified downloads and a USB-console-prompt regression. Designated-board and deployed acceptance remain open. No remote D1/Worker operation, live-PC certificate rotation, owner production-key creation or device/eFuse activation has occurred. See [Arabic execution guide](docs/security/SECURITY-OPERATIONS-AR.md) and [ADR-027](docs/adr/ADR-027-security-operations-and-recoverable-main.md).

### Historical checkpoint: Main TLS, mobile and device protection candidate — 28 October 2026

Main pilot.8 requires endpoint identity checks; provisioning validates exact certificate SAN/validity before flash and credential transfer. Windows supports DNS/IP SAN issuance and non-overwriting candidate preparation. Tester 0.6.1 captures actual Secure Boot/encryption state without granting acceptance; an optional firmware startup gate requires both already enabled. No eFuses or production keys have been changed. Both mobile dependency trees received compatible patches, but retain 3 High / 5 Low Expo-tooling package entries each. Local backend 1111 tests and Tester 78 tests passed; both mobile exports passed. Native CI and physical acceptance are separate. Remote D1 migration remains blocked on Cloudflare authentication. See [TLS rollout](docs/security/MAIN-TLS-ENDPOINT-IDENTITY-WORK-PACKAGE.md), [device/mobile/deployment status](docs/security/DEVICE-PROTECTION-AND-MOBILE-STATUS.md) and [ADR-026](docs/adr/ADR-026-main-tls-identity-and-device-security-gate.md).

### Historical checkpoint: Security phase two candidate — 28 October 2026

The unmerged security candidate now adds D1-backed company-cookie revocation and migration 0003. Copied cookies are rejected after logout; company key rotation invalidates old sessions. Legacy company cookies require re-login; apply the additive migration before matched Worker deployment. No remote migration/deployment has been performed.

Vitest 5 migration retains all 1101 backend / 357 frontend tests; cloud includes 30 tests. All-dependency npm scans for backend/frontend/company-cloud report zero affected entries in the candidate, including development tools. Mobile/Python/vendor/device-trust work is not certified. The later Main TLS candidate above removes firmware exceptions with certificate identity preflight; installed-site rollout remains open. See [phase-two guide](docs/security/COMPANY-SESSIONS-AND-TEST-TOOLING-REMEDIATION.md).


Historical audit reviewed 28 October 2026. This subsection records the audit baseline, not current integration status; dated evidence is preserved in [the pre-audit snapshot](docs/archive/2026-10-28-pre-audit/PROJECT_STATE.md).

### Historical checkpoint: Phase-one checkpoint (superseded by phase two above) — 28 October 2026

User-authorized A02/A03 fixes are implemented on `fix/customer-auth-audit`, not yet merged/deployed: bounded customer login throttling; credential-bound customer tokens; old token rejection after own/admin/offline password replacement; replacement session installed by the matching frontend. Existing customer sessions must log in again on initial upgrade. Compatible lockfile updates and deliberate Nodemailer 10 upgrade reduce backend/frontend production npm audit entries to zero in the candidate; Phase-one development/tooling and company-session findings are addressed in the later phase-two source candidate above; Main TLS, mobile dependencies and production device trust remain open.

Local Node24 verification: backend 1101 tests/164 files; frontend 357 tests/64 files; typecheck/lint/format/build and documentation checks. See [remediation design and rollout](docs/security/CUSTOMER-AUTH-AUDIT-REMEDIATION.md) and [ADR-024](docs/adr/ADR-024-customer-access-token-credential-binding.md). Remote CI and source integration remain separate gates.



## Main hardware assembly checkpoint — 24 November 2026

A component-by-component Main assembly checkpoint records the current decisions and pending checks for the ESP32-S3/Expansion Board 5 V rail, HW-519 R4, HW-125 MicroSD adapter, DS3231 V959 battery inspection, pending W5500 identification, SIM800L 4 V supply/capacitors, 24 V siren/relay/silence switch, S-72-24 24 V/3 A supply, PE/DC GND/RS485 GND distinctions, and the still-open fuse/load/physical qualification work. See [Main hardware assembly checkpoint](docs/hardware/MAIN-HARDWARE-ASSEMBLY-CHECKPOINT-2026-11-24.md).

**Next starting points (reconciled 26 November 2026):** W5500 identity and printed header mapping are now recorded in the assembly checkpoint, but supply selection and logic-level compatibility remain HOLD. DS3231 battery charging-path inspection is planned for Sunday 29 November 2026. The 24 V siren is confirmed available, but its nameplate/current data are not currently at hand; alarm fuse/switch/wire sizing remains HOLD. The relay module's contact rating and 3.3 V input compatibility also remain unverified. No hardware test is marked PASS by this checkpoint. No additional power-distribution values or fuse ratings are approved by this update. The BIO-EMS V1 Engineering Change Freeze remains ACTIVE; no software, firmware, GPIO, protocol, or platform changes are authorized.
