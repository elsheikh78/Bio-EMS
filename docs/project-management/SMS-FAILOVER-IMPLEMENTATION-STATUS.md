# SMS Failover Implementation — Working Status

Branch: `feat/sms-failover-autonomous-main`

## Approved behavior

- Main evaluates configured Warning and Critical sensor alarms locally.
- Main sends SMS through its installed SIM800L only after application-level communication with the Platform is unavailable across all enabled transports.
- Main continues local acquisition and alarm evaluation when both Main and Platform have no Internet.
- If Main itself stops, the Platform detects the missing heartbeat and emits a separate device-offline notification through the Platform's available notification path.
- Recovery is explicit and deduplicated.
- Modem acceptance is not handset delivery confirmation.

## Repository facts verified before implementation

- `firmware/site-controller-esp32s3/main/gsm.c` exposes diagnostics and one explicit SMS operation. Its submission timeout is deliberately not retried because acceptance may have occurred despite a lost response.
- `firmware/site-controller-esp32s3/main/main.c` acquires SIM-D4 readings and sends telemetry through authenticated HTTPS exchange over Ethernet, Wi-Fi, or BLE. A transport is only successful after a matching authenticated application acknowledgement.
- The Main currently has no local sensor-threshold alarm engine, no applied offline-SMS recipient/configuration bundle, and no automatic call path from an alarm transition to `bioems_gsm_sms()`.
- The Backend has an offline alarm evaluator and Local Emergency SMS service, but that service is TypeScript and is not the ESP32 modem driver.
- The current offline critical configuration contract contains critical escalation steps, but no warning-specific escalation schedule.
- Device health is derived from last-seen timestamps. Read-time health derivation is not itself an event scheduler and cannot emit a reliable one-time OFFLINE transition.

## Changes made in this branch

- Added a distinct Warning SMS failover decision reason and service-level Warning tests.
- Extended Backend SMS failover policy to treat active Warning alarms as eligible during primary communication outage, while continuing to reject SMS when primary communication is available.
- Extended the Backend local emergency SMS service to send active Warning evaluations to configured SMS targets after the configured outage delay. Critical alarms retain their existing escalation-step behavior.
- Added migration 038 for durable per-Device communication transition state.
- Added a Platform monitor scheduled every 30 seconds. It derives ONLINE / STALE / OFFLINE using the existing 120-second and 300-second thresholds and persists transitions so repeated polls do not create repeated events.
- Connected generic DEVICE_STALE / DEVICE_OFFLINE / DEVICE_ONLINE events to the notification escalation orchestrator. OFFLINE produces CRITICAL notifications to configured eligible recipients; ONLINE cancels open device notifications. Existing Main power/storage events with systemHealthId continue through their existing escalation path.
- Added automated tests for stale/offline/online transitions and notification delivery routing.
- Updated Hardware Tester source to 0.7.2 and qualification revision HQT-5, adding separate manual checks for Warning/Critical autonomous SMS, reboot/deduplication, and Platform detection when Main itself is powered off.

The existing frontend already has Configuration surfaces for sensor thresholds/delays, recipient directory, escalation policies and SMS provider settings. No frontend source has been changed yet. The existing Backend local emergency SMS service is not the ESP32 modem driver and is not, by itself, proof of autonomous Main SMS.

## Required remaining implementation

1. Connect the existing versioned, checksum-verified offline alarm configuration contract to the real controller-runtime exchange and installation/device configuration source. It already models sensor thresholds, warning/critical delays, SMS targets and critical escalation; the missing part is the production delivery path to Main.
2. Add an authenticated bounded/chunked configuration transfer suitable for the current AES-GCM frame limits; persist only the exact last acknowledged/applied revision on Main. Do not enable autonomous sending without a valid applied configuration.
3. Add an ESP32-local evaluator using actual SIM-D4 acquisition samples, with deterministic NORMAL/PENDING/ACTIVE/FAULT/RECOVERED transitions and monotonic-time protection.
4. Persist alarm lifecycle and SMS submission journal across reboot. Distinguish NOT_SUBMITTED, SUBMISSION_UNKNOWN, MODEM_ACCEPTED and delivery-report states. Never blindly retry an ambiguous CMGS submission.
5. Trigger Main SMS only when every enabled Main-to-Platform transport fails its authenticated application exchange; link state alone is insufficient. Clear outage state only after a valid application acknowledgement.
6. Add recovery notification and reconnect reconciliation rules without duplicate SMS. Preserve the existing Main sample queue semantics; replayed historical samples must not create new alarms.
7. Complete customer/System Owner UI status for the exact Main-applied SMS policy revision and recipient routing. Existing threshold, recipient and escalation pages should remain the source of truth; avoid duplicate configuration stores.
8. Run Backend/frontend/firmware/Tester CI and controlled physical qualification: SIM800L registration and 2G availability, antenna, SIM credit, modem burst current and 4V rail stability, UART interface, full network outage, reboot persistence, and actual handset receipt.

## Architecture decision requiring a controlled documentation update

The existing product decision document describes COM-CELL as the independent LTE/SMS gateway. The current approved implementation task explicitly targets the SIM800L installed in Main for autonomous fallback. This branch uses the installed Main modem for this task and does not make COM-CELL a prerequisite. The broader product architecture decision remains unchanged until separately reviewed.

## Safety and acceptance boundary

- No changes are made directly to `main`.
- No Firmware source has been changed yet; no firmware build or physical hardware test is claimed.
- Hardware Tester HQT-5 adds evidence requirements only; the SMS failover tests are manual and cannot PASS from a simulated run.
- `MODEM_ACCEPTED` is not equivalent to delivery to a handset.
- Platform heartbeat transitions are now source-implemented but remain untested by CI/hardware in this session.
- Do not deploy this branch as a completed autonomous alarm system until the firmware, applied configuration transfer, frontend status, integration and hardware acceptance items pass.
