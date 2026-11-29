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

- Added a distinct Warning SMS failover decision reason.
- Extended Backend SMS failover policy to treat active Warning alarms as eligible during primary communication outage, while continuing to reject SMS when primary communication is available.
- Extended the Backend local emergency SMS service to send active Warning evaluations to the configured SMS targets after the configured outage delay. Critical alarms retain their existing escalation-step behavior.
- Added policy and service tests for Warning eligibility.

These Backend changes do **not** implement autonomous SMS on the ESP32 and must not be represented as completion of the approved end-to-end requirement.

## Required remaining implementation

1. Define a versioned, authenticated, checksum-verified offline alarm/SMS configuration contract that includes sensor thresholds, warning/critical delays, recipients, warning routing, critical escalation and effective revision.
2. Persist only the last exactly acknowledged/applied configuration on Main. If no valid applied configuration exists, do not send externally configured SMS; report not-ready when the Platform is reachable.
3. Add an ESP32-local evaluator using the actual SIM-D4 acquisition samples, with deterministic NORMAL/PENDING/ACTIVE/FAULT/RECOVERED transitions and monotonic-time protection.
4. Persist alarm lifecycle and SMS submission journal across reboot. Distinguish NOT_SUBMITTED, SUBMISSION_UNKNOWN, MODEM_ACCEPTED and delivery-report states. Never blindly retry an ambiguous CMGS submission.
5. Trigger SMS only when every enabled Main-to-Platform transport fails its authenticated application exchange; link state alone is insufficient. Clear the outage state only after a valid application acknowledgement.
6. Add a Platform-side heartbeat transition worker that emits deduplicated DEVICE_STALE / DEVICE_OFFLINE / DEVICE_ONLINE transitions without side effects in read handlers.
7. Add recovery events and replay/reconciliation rules without duplicating already accepted SMS.
8. Qualify on real hardware: SIM800L registration and 2G availability, antenna, SIM credit, modem burst current and 4V rail stability, UART interface, offline operation, reboot persistence, and actual handset receipt.

## Architecture decision requiring a controlled documentation update

The existing product decision document describes COM-CELL as the independent LTE/SMS gateway. The current approved implementation task explicitly targets the SIM800L installed in Main for autonomous fallback. This branch uses the installed Main modem for this task and does not make COM-CELL a prerequisite. The broader product architecture decision remains unchanged until separately reviewed.

## Safety and acceptance boundary

- No changes are made directly to `main`.
- No firmware build or hardware test is claimed by this source-only change.
- `SENT` / modem acceptance is not equivalent to delivery to a handset.
- Do not deploy this branch as a completed autonomous alarm system until the remaining firmware, Platform, integration and hardware acceptance items pass.
