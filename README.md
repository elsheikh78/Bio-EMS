# BIO-EMS

Environmental monitoring platform with local operations, controlled installation/provisioning, a separate company cloud and customer Viewer, two mobile applications, Direct-16 ESP32-S3 firmware and a standalone hardware qualification tool.

**Engineering governance:** The blanket BIO-EMS V1 Engineering Change Freeze was revoked by the project owner on 1 December 2026, until further notice. Normal engineering review, testing, safety, release and deployment controls remain applicable. See [current project state](PROJECT_STATE.md) and the [historical freeze policy](ENGINEERING_CHANGE_FREEZE_V1.md).

Merged Main resilience and System Owner feature controls (PR #316, 31 October 2026): [implementation and qualification guide](docs/current/MAIN-RESILIENCE-AND-FEATURE-SETTINGS.md).

Product source version: **0.22.0 (Direct-only engineering candidate)**. Source changes do not create a tagged or approved release. Current source, candidate/merged distinctions, security findings and acceptance boundaries are maintained only in [PROJECT_STATE.md](PROJECT_STATE.md).

Open hardware/deployment checks and the required follow-up reminder list are tracked in [PROJECT_STATE.md](PROJECT_STATE.md#open-tests-and-follow-up-reminders--do-not-infer-pass-from-ci). Passed CI does not close physical acceptance.

## Start here

| Need | Document |
| --- | --- |
| Current state and evidence limits | [Project state](PROJECT_STATE.md) |
| All documentation and preserved history | [Documentation index](docs/README.md) |
| Direct-only commissioning and bench steps in Arabic | [دليل التشغيل العربي](docs/current/DIRECT-ONLY-OPERATOR-AR.md) |
| 0.22.0 post-change audit and evidence | [Direct-only audit](docs/audit/2026-12-15-direct-only/README.md) |
| Direct-16 bench tests and SD troubleshooting (20–23 December) | [Bench evidence and replay test plan](docs/hardware/evidence/DIRECT-16-BENCH-2026-12-23/README.md) |
| 28 October code/documentation audit | [Audit report](docs/audit/2026-10-28/README.md) |
| System architecture and data flow | [Software architecture](docs/current/SOFTWARE-ARCHITECTURE.md) |
| Run/build/test source | [Developer guide](docs/current/DEVELOPER-AND-TESTING.md) |
| Platform operator responsibilities | [Platform operations](docs/current/PLATFORM-OPERATIONS.md) |
| Standalone hardware tests and firmware upload | [Hardware guide](docs/current/HARDWARE-AND-FIRMWARE.md) |
| Cloud, Viewer and mobile applications | [Cloud/mobile guide](docs/current/CLOUD-AND-MOBILE.md) |
| Security boundaries and recovery | [Security guide](docs/current/SECURITY-AND-IDENTITY.md) |
| Build, deployment and restore | [Release/recovery guide](docs/current/BUILD-RELEASE-AND-RECOVERY.md) |
| Qualification and field acceptance | [Acceptance guide](docs/current/QUALIFICATION-AND-ACCEPTANCE.md) |

## Repository map

`backend/`: Express/TypeScript, SQLite, InfluxDB integration, MQTT and durable operational services. `frontend/`: React/MUI local and System Owner workspaces. `company-cloud/`: Worker/D1 company administration, remote jobs and customer Viewer. `company-mobile/`: restricted company WebView shell. `mobile/`: separate customer monitoring app. `firmware/`: Direct-16 Main operating source. `tools/hardware-tester/`: offline bench tool. `installer/windows/`: governed Windows setup/update/restore scripts.

Read [PROJECT_RULES.md](PROJECT_RULES.md) and [CONTRIBUTING.md](CONTRIBUTING.md) before changing behavior. Builds do not establish field acceptance. Critical/High dependency advisories remain open; use the audit findings for remediation planning.

- [Central Main backup, SD, power supervision and acceptance](docs/hardware/MAIN-CENTRAL-BATTERY-AND-SD-2026-10-18.md)

Main network and optional battery settings (Admin/System Owner candidate): [operation and rollout](docs/current/MAIN-NETWORK-AND-OPTIONAL-BATTERY.md).
