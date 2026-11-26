# BIO-EMS Repository Reconciliation Audit
**Audit date:** 2026-11-26  
**Repository:** `elsheikh78/Bio-EMS` (private)  
**Audited branch:** `main`  
**Audited commit:** `44e34c8fe4aaace4937c6d23fd4ec11d2dbd8281`  
**Tree:** `44e34c8fe4aaace4937c6d23fd4ec11d2dbd8281`  
**Audit branch:** `audit/repository-reconciliation-2026-11-26`  
**Status:** Phase 1 — repository inventory, merge/branch reconciliation and documentation conflict identification. Documentation-only corrections are committed on the audit branch; CI/link validation is pending. No product code, firmware, database, platform, configuration default, release or deployment behavior is changed.

## 1. Executive result

The repository is active and the latest default-branch commit is the 24 November Main full-system wiring review. The repository has a coherent documentation archive and an existing 28 October code/documentation audit, but the current status entrypoints were not fully reconciled after merged PR #319 and the 5–24 November hardware documentation updates.

The highest-priority issue is **documentation drift**: the root state, README, changelog, hardware guide, qualification guide, release guide and Tester/Firmware instructions still describe the PR #316 baseline (Main pilot.10 / Tester 0.7.0 / HQT-3) as current, even though PR #319 is merged and the source contains Main pilot.11 / Tester 0.7.1 / HQT-4 / migration 37. Some individual files already mention the newer baseline, creating inconsistent instructions. The latest recorded dependency scan (28 October) also leaves A01 open; no fresh dependency scan was run in this audit.

The audit also found a source-level contract inconsistency in `tools/hardware-tester/integrated.py`: the firmware allowlist accepts pilot.7, pilot.8, pilot.10 and pilot.11, but omits pilot.9, while the rejection message says validated pilot.9 is required. This means the allowlist and diagnostic message disagree in both directions. It is recorded as a code finding only; the V1 Engineering Change Freeze prohibits changing code without separate, explicit approval.

## 2. Repository inventory

- Default branch: `main`; no branch protection is reported by the branch listing.
- Current tree: **1,576 files and 206 directories**. The complete path/blob inventory is [current-main-tree-inventory.json](current-main-tree-inventory.json) (Git blob SHAs identify stored objects; they are not SHA-256 file digests).
- Top-level areas: `.github/`, `backend/`, `company-cloud/`, `company-mobile/`, `deployment/`, `diagrams/`, `docs/`, `firmware/`, `frontend/`, `installer/`, `mobile/`, `tools/`.
- The 28 October audit inventory records 1,207 tracked files at that earlier baseline. The 369-file difference is a date/baseline delta, not evidence of deletion or corruption; a fresh inventory and archive-accounting update are required in the next audit pass.
- No KiCad schematic/PCB/project files or LTspice simulation files were found in the current tree. BIO-EMS CAD work has therefore **not yet started in this repository**.
- Latest published tag/release: `v0.20.0`, published 2026-09-07. Product source `VERSION` remains `0.20.0`; merged PR #319 does not create a new product release.

## 3. Merge and work-status reconciliation

### Confirmed merged

| PR | Merge | Result |
|---|---|---|
| #313 | 2026-10-29 | Customer/company session security and Main TLS source remediation; live deployment/production trust gates remain separate |
| #316 | 2026-10-31 | Main resilience, encrypted BLE fallback, SD replay and owner feature controls; historical baseline pilot.10 / Tester 0.7.0 / HQT-3 |
| #317 | 2026-10-31 | Integration receipt and remaining acceptance reminders |
| #318 | 2026-10-31 | Documentation alignment to PR #316 |
| #319 | 2026-11-01 | Admin/Owner Main network settings, optional central battery policy, migration 37, Main pilot.11, Tester 0.7.1 and HQT-4 |
| #320 | 2026-11-05 | Four-CAT6 folded RS485 design Rev 0.2; engineering draft, not released for energising |
| #321 | 2026-11-06 | Central 8S LiFePO4 / 20 Ah / four-hour design target; draft, not a tested runtime guarantee |
| #322 | 2026-11-06 | Active BIO-EMS V1 Engineering Change Freeze |

PRs #304–#312 and earlier merged PRs are part of the current `main` ancestry; the October audit and Tester consolidation are already integrated. Do not reimplement their completed scope.

### Closed but not merged

| PR | Status | Reconciliation |
|---|---|---|
| #323 | Closed, unmerged, draft; 2 unique commits on `study/humidity-integration-2026-11` | HUM-01 is a separate engineering study, not current-main approved implementation. Preserve as a candidate; do not merge or implement its proposed humidity work without a separate scope decision. |
| #303 | Closed, unmerged | Superseded by merged PR #304, which implemented the RTC/SIM800L bench interfaces and later wiring reference. Do not repeat #303. |
| #302 | Closed, unmerged | Superseded by merged standalone Tester work (#305, #308–#311 and subsequent releases). Do not resurrect the early Tester candidate. |

### Open work items

No open pull requests were returned by the repository PR search. Three GitHub issues are open:
- #232 — SYSTEM_OWNER production commissioning: implementation evidence is recorded, but production keyring, Production Setup and end-to-end production commissioning/security acceptance remain open.
- #236 — password reset/recovery lifecycle: remains an open release gate.
- #238 — installer identity, clean install/repair and platform backup/restore: remains an open work package/release gate.

Issue #234 is closed although its displayed work-package checklist retains unchecked items. Its closure must not be interpreted as proof that every listed acceptance item passed; reconcile against current code and provider evidence before reusing that checklist.

## 4. Non-main branch audit

The current branch list contains five non-main branches. Comparison is against current `main`:

| Branch | Compare result | Disposition |
|---|---|---|
| `docs/wiring-reference-2026-10-20` | Diverged; 1 ahead / 49 behind | Historical wiring candidate; newer merged #304/#320 and 24-Nov review supersede its physical topology. Retain pending controlled cleanup. |
| `feat/sim-nano-usb-flashing` | Behind; 0 ahead / 201 behind | No unique commits relative to main; obsolete candidate. |
| `feat/standalone-hardware-qc-tester` | Diverged; 1 ahead / 49 behind | Early Tester candidate; superseded by merged standalone Tester 0.7.1. |
| `feature/hardware-lab-qualification` | Diverged; 33 ahead / 202 behind | Old platform Hardware Lab implementation. Merged PR #311 moved new qualification to standalone Tester and retired Hardware Lab write paths; do not merge this branch. |
| `study/humidity-integration-2026-11` | Diverged; 2 ahead / 4 behind | Contains closed/unmerged PR #323 study; preserve as a candidate, not current-main work. |

No branches were deleted. The historical cleanup trigger issues #242/#243 are closed, but the above non-main refs still exist; do not repeat branch deletion without a fresh SHA-pinned review and explicit cleanup approval.

## 5. Confirmed current source baseline

- Product: `0.20.0`; latest published tag remains `v0.20.0` from 7 September.
- Main firmware: `0.1.0-pilot.11`.
- Nano firmware: `0.1.0-bench.2`.
- Standalone Hardware Tester: `0.7.1`.
- New qualification runs: `HQT-4` (21 steps).
- Client database migration: 37.
- PR #319 merge commit: `e3da75179feea61f556c4cafcce3c71f2511d768`.
- Central backup battery is optional and defaults to not fitted. HQT-4 NOT FITTED evidence is not a battery endurance pass.
- Main + four SIM-D4 folded RS485 Rev 0.2 remains an engineering draft, initial commissioning SIM1 only, not released for energising.
- Main full-system wiring review Rev 0.1 and Main assembly checkpoint dated 24 November are the latest repository hardware records.

## 6. High-priority documentation conflicts

| ID | Conflict | Required correction |
|---|---|---|
| DOC-01 | `PROJECT_STATE.md` says PR #319 is a candidate and presents #316 pilot.10 as current | Record #319 as merged; state pilot.11 / Tester 0.7.1 / HQT-4 / migration 37 as current source baseline; demote #316 section to dated history |
| DOC-02 | Root README still points to #316 as the latest integration and calls network/battery settings a candidate | Update navigation/status references without turning README into a second status ledger |
| DOC-03 | CHANGELOG has #319 under “source candidate” despite its merge | Mark merged source status and add the subsequent hardware/freeze documentation milestones |
| DOC-04 | Current Hardware, Release/Recovery, Qualification, Tester and ESP32 firmware guides still describe pilot.10 / Tester 0.7.0 / HQT-3 | Add an explicit newer baseline and mark the prior instructions historical/superseded where necessary |
| DOC-05 | RISK_REGISTER still describes A02/A03/A04/A05 as unmerged candidate fixes | Reconcile source remediation from merged #313 while retaining live deployment, production trust and hardware acceptance gates |
| DOC-06 | Documentation index omits the 24-Nov Main full-system review and assembly checkpoint | Add the current engineering source links and source hierarchy |
| DOC-07 | 24-Nov Main checkpoint says W5500 photos are still expected on 25-Nov | Update to owner photo identification; retain power/logic verification HOLD |
| DOC-08 | `integrated.py` accepts pilot.11 but its rejection message says pilot.9 | Record as source defect; no code edit under the active freeze without specific approval |
| DOC-09 | The 20-Oct wiring schedule contains an older LS1 interface while the 24-Nov HW-519 R4 checkpoint describes direct-UART intent | Owner decided 26-November that LS1 will NOT be used. Supersede the older LS1 path; verify HW-519 R4 direct-UART 3.3 V electrical compatibility before wiring |

## 7. Hardware truth and unresolved holds for CAD

The controlling hardware hierarchy is:
1. 24-Nov Main full-system wiring review (current cross-document review record);
2. 24-Nov Main hardware assembly checkpoint (owner-confirmed parts and pending inspections);
3. 5-Nov folded RS485 Rev 0.2 (physical four-SIM interconnect concept);
4. 20-Oct peripheral wiring reference (retained earlier interface record only where not superseded).

Owner decision 26-November: LS1 is excluded from the Main design. The 20-October peripheral schedule and five legacy wiring-reference SVGs still depict LS1; their current documents are marked superseded/historical and must not be used for assembly, purchasing or CAD. The old generator/source is retained for traceability only. The intended Main UART path is direct ESP32 GPIO17/18 to HW-519 R4, but wiring remains HOLD until R4 supply and TXD/RXD levels are verified 3.3 V-safe. If incompatible, stop for a separately approved interface solution; do not silently reintroduce LS1.

W5500 has been visually identified from owner-provided photos as a standard blue W5500 breakout with HR911105A MagJack, 25 MHz crystal, 1117C regulator and a 2×5 header. The printed SPI/control mapping is provisionally GPIO12/SCLK, GPIO11/MOSI, GPIO13/MISO and GPIO10/SCS; GND is identified. RST/INT remain unused in the current intent. The board article's 5 V/3.3 V input claims are not sufficient to approve the actual power path: regulator input, IO levels and supply selection remain HOLD.

Other unresolved CAD/HOLD items:
- HW-519 R4 direct-UART logic supply and 3.3 V TXD/RXD compatibility; LS1 explicitly excluded. Bus-side GND vs logic/DC GND topology remains HOLD.
- CAT6 impedance/gauge, 24 V voltage drop, connector contact numbering/current rating, DPST truth tables and R16 break-before-make.
- Termination and bias/fail-safe values.
- Main 5 V terminal mapping on the Wonjiz 44-pin expansion board.
- DS3231 V959 backup battery charging path (inspection planned 29-November).
- Relay input GPIO/3.3 V compatibility, contact rating and 24 V siren current/inrush.
- SIM800L 4 V burst voltage/current at the modem.
- Final branch fuses, conductor sizes and connector ratings based on measured load.
- Optional 8S LiFePO4 design remains a draft and must not be assumed fitted.

No final schematic, PCB layout, BOM release, energisation approval or hardware acceptance can be claimed from the repository documents alone.

## 8. Audit limitations and next pass

This Phase 1 review inventories the current tree, branches, recent PR integration states, open issues and cross-document status. It is **not** a line-by-line certification of all 1,576 files, a penetration test, a fresh complete CI run, a live deployment check or physical hardware acceptance. The 28 October audit remains useful historical evidence but does not cover later PR #319 source changes.

Next pass:
1. Reconcile all current entrypoints and version/procedure references against PR #319 and the 24-Nov hardware records.
2. Re-run the documentation archive/link checker and its fixture tests on this exact branch.
3. Review PR #319 source/test changes and all affected firmware/Tester contracts; record any code findings without changing frozen code.
4. Inspect remaining module/domain docs for stale status, duplicated specifications, invalid local links and requirement-vs-implementation ambiguity.
5. Produce a fresh inventory and a single discrepancy/decision matrix.
6. Open a review PR; do not merge, deploy, flash or change frozen product behavior without the applicable explicit approval.

## 9. Documentation corrections prepared on the audit branch

The following current entrypoints and records have been reconciled to the verified PR #319 / 24-November baseline: `PROJECT_STATE.md`, `README.md`, `CHANGELOG.md`, `docs/README.md`, `RISK_REGISTER.md`, `IMPLEMENTATION_PLAN.md`, `docs/current/HARDWARE-AND-FIRMWARE.md`, `docs/current/BUILD-RELEASE-AND-RECOVERY.md`, `docs/current/QUALIFICATION-AND-ACCEPTANCE.md`, `docs/current/MAIN-RESILIENCE-AND-FEATURE-SETTINGS.md`, `docs/current/MAIN-NETWORK-AND-OPTIONAL-BATTERY.md`, `tools/hardware-tester/README.md`, `tools/hardware-tester/OPERATING_FIRMWARE_GUIDE.md`, `firmware/site-controller-esp32s3/README.md`, `docs/hardware/MAIN-HARDWARE-ASSEMBLY-CHECKPOINT-2026-11-24.md`, and `docs/hardware/MAIN-FULL-SYSTEM-WIRING-SCHEDULE-REVIEW-2026-11-24.md`.

The update explicitly retains historical PR #316 / pilot.10 / HQT-3 evidence as history, marks PR #319 as merged, makes central battery NOT FITTED an accepted optional state rather than a mandatory test failure, updates W5500 identification without approving its power path, and preserves all unresolved electrical HOLDs. No old document was deleted; dated history and source evidence remain available.

## 10. Phase 2 — targeted source review of merged PR #319

PR #319 changed 47 files (+1,420 / -58) and merged at `e3da751`. Targeted review sampled the backend network-settings store/route, controller-health and feature-policy paths, migration 37, firmware runtime-policy parser/offer/confirm/rollback and optional power-input handling, the Admin/Owner settings page, and Tester integrated identity/diagnostics.

Positive controls observed in the reviewed paths:
- Wi-Fi credentials are stored as AES-256-GCM ciphertext with binding-specific authenticated data; the API returns SSID/configured state, not the password.
- Policy and credential writes are wrapped in a database transaction; stale revisions and unsupported firmware are rejected.
- The Admin route requires ADMIN; the Owner route is separately mounted behind platform authentication. OPERATOR/VIEWER denial tests exist.
- Firmware requires a candidate Wi-Fi change to be confirmed through Wi-Fi, retains a committed policy and rolls back an unconfirmed candidate after 60 seconds.
- The central-battery setting defaults false; when not fitted, firmware reports mains/battery inputs as unknown/null and backend health processing does not infer recovery or create those power incidents.
- PR #319 records backend 1,125 tests, frontend 364 tests, Tester 79 tests and host runtime-policy tests in its merge description. This is merge evidence, not a fresh execution in this audit session.

Source findings requiring follow-up:
- **CODE-01:** `tools/hardware-tester/integrated.py` allowlists pilot.7, pilot.8, pilot.10 and pilot.11, omits pilot.9, but its error message says pilot.9 is required. The allowlist and diagnostic disagree. The current pilot.11 path has a positive test; older pilot.9 compatibility is not covered by the shown test.
- **DOC-CODE-02:** `tools/hardware-tester/diagnostics.py` docstring still describes “pilot.9 bench commands” while the returned expected firmware is pilot.11.
- **SEC-SCOPE-01 (review required, not confirmed exploitable):** `requireNetworkAdmin` checks role ADMIN and the route lists all active bindings in the local database. The authenticated principal carries no explicit site ID. This may be correct for the current single-customer local installation / customer-wide ADMIN model, but the site authorization contract must be confirmed against P8/customer-RBAC requirements before claiming per-site restriction. Existing PR #319 tests cover role denial and active bindings, not distinct site-scope isolation.
- No product-code change was made. These findings remain subject to the active V1 Engineering Change Freeze and require explicit approval before remediation.

## 11. Validation performed on the audit branch

- Enumerated the reconciled audit-branch tree: **1,577 files / 207 directories** (main baseline plus the new audit report and audit directory).
- Checked Markdown local file links in 17 updated/current entrypoint documents against the audit branch: **0 missing local targets**.
- The PR documentation workflow completed successfully: **3 documentation-integrity unit tests passed; 309 immutable archived documents and 1,207 source-inventory files checked; 0 errors**. This verifies archive/link integrity, not all source code or full product acceptance.
- Backend, frontend, firmware, Windows packaging and Company Cloudflare PR checks were still running at the time of this report update.

## 12. Change boundary

This audit branch is documentation-only. It must not change backend/frontend/cloud/mobile behavior, database migrations, firmware, GPIO assignments, Modbus/RS485 protocol, package versions, release tags, deployment configuration or generated production artifacts. The BIO-EMS V1 Engineering Change Freeze remains active.
