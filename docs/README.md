# BIO-EMS Documentation

The [project state](../PROJECT_STATE.md) is the single current-state authority. This index maps documents; it does not create a second status ledger.

## Current source-backed guides

- [Software architecture and data flow](current/SOFTWARE-ARCHITECTURE.md)
- [Developer setup and test commands](current/DEVELOPER-AND-TESTING.md)
- [Platform operations and role boundaries](current/PLATFORM-OPERATIONS.md)
- [Hardware, Tester and firmware](current/HARDWARE-AND-FIRMWARE.md)
- [MAIN + four SIM-D4 Folded RS485 build, pinout and staged test design — Rev 0.2 (engineering draft)](hardware/MAIN-SIM-FOLDED-RS485-BUILD-AND-TEST-2026-11-05.md)
- [Main full-system wiring review — 24 November 2026 (engineering review draft)](hardware/MAIN-FULL-SYSTEM-WIRING-SCHEDULE-REVIEW-2026-11-24.md)
- [Main hardware assembly checkpoint — 24 November 2026](hardware/MAIN-HARDWARE-ASSEMBLY-CHECKPOINT-2026-11-24.md)
- [Central LiFePO4 4-hour backup power design — Rev 0.1 (engineering draft)](hardware/MAIN-LIFEPO4-4H-BACKUP-POWER-DESIGN-2026-11-06.md)
- [Main failover, critical hardware alarms and owner feature settings](current/MAIN-RESILIENCE-AND-FEATURE-SETTINGS.md)
- [Main resilience integration evidence — 31 October 2026](hardware/evidence/MAIN-RESILIENCE-INTEGRATION-2026-10-31.json)
- [Cloud, Viewer and mobile](current/CLOUD-AND-MOBILE.md)
- [Security and identity](current/SECURITY-AND-IDENTITY.md)
- [Build, release and recovery](current/BUILD-RELEASE-AND-RECOVERY.md)
- [Qualification and acceptance](current/QUALIFICATION-AND-ACCEPTANCE.md)
- [Documentation lifecycle and maintenance](current/DOCUMENTATION-MAINTENANCE.md)

## Audit and historical evidence

[1 December repository status and blocker review](audit/2026-12-01/REPOSITORY-STATUS-AND-BLOCKER-REVIEW.md) records the current main SHA, PR/branch states, CI artifact-quota blocker, source/documentation findings and owner-reported hardware evidence boundaries. The [26 November repository reconciliation audit](audit/2026-11-26/REPOSITORY-RECONCILIATION-AUDIT.md) preserves the earlier Phase 1/2 review and its [current main Git tree inventory](audit/2026-11-26/current-main-tree-inventory.json) records the earlier 1,576-file inventory and Git blob SHAs. [28 October code/documentation audit](audit/2026-10-28/README.md) contains the earlier source-review scope, findings, dependency advisories, verification evidence, source inventory and per-document classification. [Pre-audit snapshot](archive/2026-10-28-pre-audit/INDEX.md) preserves original documents byte for byte. The [archive index](archive/README.md) also retains earlier historical records in place.

ADRs remain in `adr/`; active specifications remain in `architecture/`, `security/`, `deployment/`, `hardware/`, `requirements/` and other domain folders. A date does not revoke a requirement. Historical work-package entrypoints now link to original evidence and current guides. Retained specifications carry a review boundary: proposed requirements are not a promise that all controls are implemented. Consult the source guide and findings when actual code differs from a requirement; obtain an approved change rather than silently weakening the requirement.

The document inventory excludes build files named CMakeLists.txt and the executable dependency specification requirements.txt. Images, diagrams, certificates and test-result binaries are retained as assets; this refresh does not alter their recorded evidence.

- [Central Main backup, SD, power supervision and acceptance](hardware/MAIN-CENTRAL-BATTERY-AND-SD-2026-10-18.md)
