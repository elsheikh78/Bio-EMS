# Platform Operations and Responsibilities

Updated 31 October 2026 after PR #316. Use [PROJECT_STATE](../../PROJECT_STATE.md) to distinguish merged source, CI packages, installed state and remaining acceptance checks.

## Identities and daily operation

Customer users authenticate to the local platform with customer roles ADMIN/OPERATOR/VIEWER. System Owner uses a separate commissioning/authentication/MFA/session boundary and governs installation and platform operations. A customer ADMIN is not automatically a System Owner; installing a client must not silently create an owner principal. Permission checks are server enforced; a visible/hidden control is not authorization evidence.

Use the operational workspace for monitored areas, sensors/devices, live readings, alarm handling and reports. Configure thresholds/delays, recipient directory, escalation and provider settings only within the role/permission policy in the current UI/API. Older documents proposing customer topology editing do not override implemented permissions. Record any policy discrepancy as a product decision rather than using a privileged engineering workaround.

For an alarm, inspect current/stale readings, event chronology, acknowledgement and return-to-normal state separately. Acknowledgement does not manufacture recovery. Provider test success, actual message arrival and human response are separate records. Export reports for the controlled scope/date/timezone and retain calibration/reference context.

## Installation and device provisioning

System Owner defines the logical installation and validates its revision. New
ESP32-S3 commissioning requires Direct DS18B20, the intended number of
channels, a bus B1–B8 and a unique valid factory ROM per channel. A new
candidate installation targets pilot.15. Stop before editing an existing
bound controller: back up its configuration/history and verify the intended
migration separately. A recorded binding or an uploaded binary alone does not
prove that the new revision is running on the board.

For a new bench unit, first verify one Direct probe in the standalone Tester.
A blank board is not accepted by Client provisioning: install and verify the
matching operating image in Tester first. Then use the matching Client
**System Owner → Installation Builder** for the
map and **Device provisioning → Flash & Bind** for the intended unbound
controller. Confirm exact device identity, firmware compatibility, reported applied configuration revision/checksum and new
readings attributed to the correct channels. Change Wi-Fi settings only through
the approved Owner workflow. Do not share credentials in evidence exports.
Standalone firmware flashing does not pair a device.

Source navigation: `frontend/src/` owner/installation features; `backend/src/modules/installation/`, `modules/device-pairing/`, platform operations routes and provisioning services. Detailed retained operating instructions are in installation identity, provisioning and commissioning documents; their dated evidence is not a new acceptance result.

## System Owner feature settings and critical Main alarms

Open **System Owner → System feature settings** (`/system-owner/settings`). Select the local platform or Main binding, review the warnings, enter a reason and save. Main controls cover the three communication paths, SD buffering/replay, power/storage alarms and occupancy threshold. Platform optional switches cover reports, calibration, notifications, backups and updates. At least one path must stay enabled; replay needs storage. Core authentication, audit and owner recovery remain protected. Credentials/channel/cloud controls retain their existing pages.

A saved revision is not proof of device application: check the applied revision and last contact. An unreachable trial rolls back after 60 seconds; save a new revision to retry a rejected change. Configure automatic Ethernet → Wi-Fi → BLE commissioning with Wi-Fi fallback credentials before relying on it. Customer ADMIN cannot edit these owner policies.

Power/card faults use CRITICAL/highest-priority escalation, immediate eligible-recipient dispatch and five-minute repeats until ACK/recovery. Acknowledge through the authorized customer Alarms page or owner settings; ACK is not measured recovery. Unwired supply inputs stay unknown. No remote alert is immediate while all three host paths are lost, The separate controller-side SIM800L fallback code is retained for eligible sensor alarms; it requires valid Direct binding and applied recipient/configuration, storage/journal readiness, powered Main, a qualifying link outage and an available modem/network. Handset receipt remains a physical test. See [operating details](MAIN-RESILIENCE-AND-FEATURE-SETTINGS.md); keep reminding the owner of relevant open HW/DEP IDs in project-state follow-up.

## Hardware tests

All **new qualification** belongs in [standalone Hardware Tester](HARDWARE-AND-FIRMWARE.md). In the candidate there is no System Owner Hardware Lab test UI. Former API writes are retired (410); historical reads remain authenticated and preserved. Do not call legacy repository mutators directly, delete historical rows, or assume old platform runs have been imported into Tester.

Tester evidence uses its own local `qc.sqlite`, exported records and PDFs. Link the unit serial, physical assembly labels, source/image hashes and run IDs into controlled commissioning evidence. Keep provisioning evidence and hardware qualification reports separately identifiable.

## Recoveries and escalation

Use governed customer password recovery or manufacturer-authorized offline ADMIN recovery. Owner recovery is a separate workflow with separate trust material. Do not expose manufacturer private keys or signing tools on a customer machine. PR #313 added customer credential-change session invalidation. Treat suspected compromise as an incident and verify the deployed version and session revocation; do not use the older pre-remediation statement as current behavior.

Use the [build/recovery guide](BUILD-RELEASE-AND-RECOVERY.md) for backups, restore and signed updates. Do not replace a running database file by hand or assume copying SQLite recovers Influx history. Field commissioning remains gated by the [acceptance matrix](QUALIFICATION-AND-ACCEPTANCE.md).
