# SMS Failover Implementation — Branch Status

Branch: `feat/sms-failover-autonomous-main`  
Draft PR: [#325](https://github.com/elsheikh78/Bio-EMS/pull/325)  
Base: `main` (unchanged)

## Approved end-to-end behavior

- Main evaluates configured Warning and Critical sensor alarms locally.
- Main sends SMS through its installed SIM800L only after all enabled Main-to-Platform transports fail authenticated application-level exchange.
- Main continues acquisition and alarm evaluation while Main and Platform have no Internet.
- Main retains the last verified/applied alarm configuration and durable alarm/SMS journals across reboot. Main-side alarm recovery SMS is sent only to recipients whose corresponding alert is already recorded MODEM_ACCEPTED; an UNKNOWN or never-submitted alert does not generate a recovery SMS.
- An ambiguous modem submission is never blindly retried. `MODEM_ACCEPTED` means accepted by modem/network, not confirmed handset delivery.
- If Main itself stops, its SIM800L cannot transmit. The Platform heartbeat monitor generates STALE/OFFLINE events through Platform notification channels; ONLINE recovery is sent only to recipients who received a prior Main communication alert.

## Implemented in this branch

### Backend and data model

- Added stable `sites.uuid` identity with migration `039`; new Site creation, installation materialization, admin bootstrap and pairing now populate it.
- Pairing response and authenticated runtime acknowledgement expose the Site UUID to Main.
- Added migration `040` and `OfflineAlarmConfigDeliveryService`: builds per-controller versioned, immutable, checksum-addressed offline alarm/SMS configuration from active sensor thresholds (including Warning-only sensors), warning/critical delays, SMS recipient endpoints and critical escalation policy.
- Added bounded authenticated `alarm_config` chunk delivery through the existing encrypted controller-runtime exchange. Main requests the next byte offset; the server responds only for the authenticated active binding.
- Configuration includes both Site UUID and controller Device identity. The contract limits Main to 16 sensor channels and 20 SMS recipients. Inactive Site/controller or empty sensor configuration produces a disabled bundle so stale local alarm rules can be cleared.
- Added Warning eligibility to the existing Backend SMS failover policy and local emergency SMS service. This Backend service is separate from the Main SIM800L path and is not represented as the ESP32 modem driver.
- Added `DeviceCommunicationMonitor`: derives NEVER_SEEN/ONLINE/STALE/OFFLINE transitions from heartbeat timestamps, creates deduplicated notification events, and suppresses a false ONLINE recovery for a device's first-ever heartbeat.
- Added Platform delivery for DEVICE_STALE and DEVICE_OFFLINE, cancellation of open communication alerts on recovery, and a warning-priority DEVICE_ONLINE recovery notification to recipients who were previously sent a STALE/OFFLINE message.
- Controller health schema accepts Main SMS configuration readiness, enabled state, worker and journal readiness, journal occupancy/capacity, config revision/checksum and outage duration.

### Firmware — Main ESP32-S3

- Pairing persists Site UUID; authenticated runtime acknowledgement refreshes it for existing installations.
- Added `offline_alarm_config.c/.h`: authenticated chunk assembly, strict Site/Device/version validation, SHA-256 verification, atomic SD persistence and retention of the last verified configuration if a new transfer is unavailable or invalid.
- Added `offline_alarm_engine.c/.h`: local WARNING/CRITICAL threshold evaluation, delays, durable active alarm identity, retained UTC activation time, and conservative escalation-delay restart after reboot. Active alarms continue to be processed for escalation even when a sensor poll fails; invalid/missing readings do not clear an active alarm.
- Added `sms_journal.c/.h`: per-recipient idempotency records on SD. QUEUED becomes NOT_SUBMITTED after reboot; SUBMITTING becomes SUBMISSION_UNKNOWN; MODEM_ACCEPTED and SUBMISSION_UNKNOWN are never resent. Journal corruption fails closed.
- Added `sms_worker.c/.h`: asynchronous SIM800L send queue, persistent pre-submit journal, bounded pre-submit retries and a primary-transport gate that suppresses queued SMS after an authenticated Platform recovery.
- Updated GSM API to distinguish NOT_SUBMITTED, SUBMISSION_UNKNOWN and MODEM_ACCEPTED. The existing `gsmtest` command remains a deliberate bench test only.
- Main reports applied config readiness/revision/checksum, local alarm-state persistence readiness, SMS worker readiness, SMS journal readiness/occupancy and current Platform outage duration in controller health.

### Platform UI and Hardware Tester

- System Owner feature page shows Main SMS config readiness, enabled state, worker/journal readiness, journal occupancy, applied revision and checksum prefix.
- Client/site Alarms page shows the same per-Main readiness, journal occupancy and current outage duration.
- Hardware Tester candidate `0.7.2` adds HQT-5 manual checks for Warning/Critical failover, no-SMS-while-Platform-acknowledges, total host-path isolation, recovery, modem ambiguity, reboot deduplication, journal corruption/capacity fail-closed behavior and Platform-side Main OFFLINE detection.

## Scope exclusions

- The separate Company Cloudflare Viewer was not changed: it is not the Main alarm-configuration or notification-delivery control plane. The failover path is implemented in the Backend runtime service, the System Owner/Client Platform surfaces, and Main firmware.

## Important boundaries and outstanding work

1. **Automated CI status (verified 2026-12-01).** All seven workflows completed successfully on PR HEAD `85ca90b141435f04d7e233be71d824835307cd11`: CI (Backend/Frontend quality gates and Company Cloudflare pilot gates), Security operations, ESP32-S3 Firmware, Documentation integrity, Standalone Hardware QC Tester, Windows Manufacturer Tools, and Internal Windows Setup. The CI workflow includes successful typecheck, lint, formatting, tests and builds for its configured jobs. Internal Windows Setup completed its firmware builds, signed offline Setup compilation, fresh installation health checks, trust deployment checks, legacy Repair ACL migration, InfluxDB backup/restore, client update worker, offline ADMIN recovery, controlled New Install and artifact upload. These are automated workflow results for this exact commit; they do not establish physical hardware qualification, field deployment, handset SMS delivery, or HQT-5 completion. No local build/test or physical hardware test is claimed.
2. **No physical hardware qualification has been performed.** SIM800L 2G registration/coverage, SIM credit, antenna, UART levels, 4V burst rail, modem transient current, SD persistence, reboot behavior and handset receipt remain HQT-5 tests.
3. The Main local alarm engine requires a valid, authenticated, applied configuration, writable SD alarm-state journal, and writable SMS idempotency journal. If either is unavailable, autonomous SMS failover is not ready; health reports the readiness state.
4. The current Main primary-outage delay is 300 seconds (5 minutes) in the config builder; it is a source default, not yet a customer-editable UI setting. Change it only through a reviewed configuration change.
5. The device reports applied configuration via controller-health telemetry after it has verified and persisted the bundle. This is not a separate command/ack protocol; the Platform UI should treat the reported revision/checksum as the evidence of application.
6. A revoked/unreachable binding cannot receive a new disable configuration while completely offline. The last verified local configuration remains active until communication returns or the binding is cleared locally. This is an inherent offline revocation boundary and must be considered in operational procedures.
7. Main-side modem acceptance is not handset delivery. A delivery report is not currently implemented; HQT-5 must independently confirm handset receipt. If Platform communication recovers, Platform-side alarm replay/reconciliation and DEVICE_ONLINE recovery remain the authoritative network recovery path.
8. The broader Product Decision describing COM-CELL as an independent LTE/SMS gateway has not been changed. This implementation task uses the SIM800L already installed in Main and does not make COM-CELL a prerequisite.
9. No source changes were made directly to `main`; all changes are isolated on this feature branch. The PR remains draft and must not be merged or deployed until tests and HQT-5 acceptance pass.

## Files added or materially changed

- Backend migrations: `039_site_uuid.ts`, `040_offline_alarm_config_revisions.ts`
- Backend config contract/service/route: `offline-critical-config.contract.ts`, `offline-alarm-config-delivery.service.ts`, `controller-runtime.route.ts`
- Backend heartbeat/notification: `device-communication-monitor.ts`, `notification-delivery.repository.ts`, `notification-escalation.orchestrator.ts`, `controller-health.route.ts`
- Firmware: `offline_alarm_config.*`, `offline_alarm_engine.*`, `sms_journal.*`, `sms_worker.*`, `gsm.*`, `main.c`
- Frontend: `SystemOwnerFeatureSettingsPage.tsx`, `ControllerHealthAlarms.tsx`
- Tester: `core.py`, `qualification.py`, operating firmware guide and HQT-5 acceptance documentation

## Firmware artifact reproducibility investigation — 2026-12-01

### Finding
Three independent ESP-IDF 5.5.5 jobs built the same Main source commit and firmware version but produced different bootloader/application hashes. The partition table matched. ESP-IDF reproducible-build mode was disabled by default; ESP-IDF documents that this mode removes build-time and path-dependent metadata from application and bootloader images.

### Changes applied on the feature branch
- Enabled `CONFIG_APP_REPRODUCIBLE_BUILD=y` in `firmware/site-controller-esp32s3/sdkconfig.defaults`.
- `package_firmware.py` now fails closed unless the generated `sdkconfig.h` proves reproducible-build mode and records `reproducibleBuild: true` in the governed firmware manifest.
- Windows Setup staging rejects Main firmware manifests without the reproducibility assertion.
- Hardware Tester packaging requires the reproducibility assertion, embeds the original governed Main manifest, records its SHA-256, and checks that every Main image offset/hash exactly matches that manifest before allowing the package to load.
- Added Hardware Tester regression coverage for missing reproducibility evidence, missing embedded source manifest, and manifest/image mismatch.
- Added the original governed firmware manifest to the Hardware Tester package so the embedded image hashes remain independently auditable.
- No Main firmware application logic or runtime behavior was changed. The A/B maintenance profile remains a separate bench-only package.

### Verification still required
- Re-run the dedicated ESP32-S3, Internal Windows Setup and Hardware Tester workflows on the updated PR commit.
- Compare bootloader, partition-table and application SHA-256 values across all three fresh artifacts. The three sets must match exactly before any Main firmware package is accepted.
- Confirm the new manifest guard passes in all three workflows.
- Do not flash any previously generated mismatching Main image. Old artifacts remain historical evidence only.
- Physical HQT-5 remains a separate, outstanding hardware acceptance gate.
