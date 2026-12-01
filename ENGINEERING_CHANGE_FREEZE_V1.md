# BIO-EMS V1 Engineering Change Freeze

**Status:** REVOKED BY PROJECT OWNER  
**Original effective date:** 2026-11-06  
**Revocation date:** 2026-12-01  
**Applies to:** All BIO-EMS repositories, branches, applications, services, cloud platforms, device firmware, configuration interfaces, and release/deployment workflows  
**End condition:** Revoked by explicit project-owner instruction on 2026-12-01

> **SUPERSEDED — NOT CURRENTLY IN FORCE.** The project owner revoked the V1 Engineering Change Freeze on 2026-12-01, effective immediately and until further notice. No blanket V1 freeze remains on software, firmware, applications, services, configuration, refactoring, dependency work, or feature development. The sections below are retained as the historical record of the policy that was in force from 2026-11-06 through 2026-12-01; their restrictions must not be applied to current work. Normal engineering controls still apply: scope and impact review, tests, security and safety review, documented decisions, PR/CI review, and separate authorization before physical flashing, production deployment, cloud-resource changes, or merging where required.

## 1. Historical purpose

The priority for this phase is to complete, validate, and release the first physical BIO-EMS device. Stability and repeatability take precedence over new features, refactoring, cosmetic changes, and non-essential optimization.

While active, this policy was a mandatory engineering constraint for hardware assembly, integration, verification, and first-device acceptance. It is now revoked.

## 2. Scope that was historically frozen (no longer frozen)

During the historical freeze period, the following areas were frozen. This restriction ended on 2026-12-01:

- Company Platform, Client Portal, Viewer Portal, and all other BIO-EMS platform applications.
- Backend, frontend, APIs, database schemas and migrations, services, installers, and deployment configuration.
- Main ESP32-S3 firmware and all SIM-unit firmware (including Arduino Nano-based SIM-D4 units).
- Firmware interfaces, pin assignments, sensor acquisition, telemetry formats, RS485 protocol, device addressing, MQTT/SSE behavior, and platform-device integration contracts.
- Existing roles, permissions, authentication, licensing, notification, reporting, and operational workflows.

No feature additions, refactoring, dependency upgrades, redesigns, protocol changes, or routine cleanup are permitted within the frozen scope.

### 2.1 Central backup battery is optional

The central backup battery is an **optional hardware configuration**, not a prerequisite for operating or releasing the BIO-EMS V1 device. The device must operate normally when no central backup battery is installed.

The agreed software/firmware behavior records this explicitly:

- The `centralBatteryInstalled` policy setting defaults to `false`, including when the setting is absent from older saved policy data.
- When the central battery is not fitted, mains/battery supervision is treated as unknown/not applicable; the platform must not generate mains-loss or low-battery incidents for that absent optional circuit.
- Existing incident history is retained. Pending/retry notifications and repeat scheduling for those optional power incidents are paused/cancelled as specified; this must not be represented as proof that power recovered or that an operator acknowledged an incident.
- Battery supervision is enabled only when the central backup circuit is actually fitted and reviewed. A software setting does not electrically switch, install, or validate a charger or battery.
- A HQT-4 `NOT FITTED` exclusion check is not a battery endurance PASS. If a central battery is fitted, its electrical safety, transfer behavior, and required autonomy must be tested separately.

The optional-battery policy and related Main network settings were implemented in merged PR [#319](https://github.com/elsheikh78/Bio-EMS/pull/319), with Main pilot.11 / Tester 0.7.1 / HQT-4 source candidate and client migration 37 recorded in the project documentation. This records source behavior and does not prove that a particular device has been flashed, installed, or physically accepted. The central battery must not be made mandatory by a later design note or capacity proposal.

## 3. Work permitted during the historical freeze

The following work may proceed, provided it does not alter frozen software or firmware behavior:

- Physical assembly, wiring, enclosure work, labeling, and component mounting.
- Hardware inspection and electrical measurements.
- Sensor, RS485, GSM, SD-card, power, battery, and backup testing.
- Hardware integration and repeatability testing using the already-approved firmware and platform versions.
- Test execution, evidence collection, fault reproduction, and diagnosis.
- Documentation updates that accurately record the existing design, wiring, procedures, measured results, and known limitations.

Documentation must not describe a proposed or untested design as implemented, verified, or accepted.

## 4. Historical exceptional-change criteria (superseded)

A change to frozen software or firmware may be considered only when there is a demonstrated critical necessity, such as:

- A defect that prevents a core V1 function from operating.
- A defect that compromises measurement integrity, data integrity, or device reliability.
- A critical communications failure that prevents essential operation.
- A critical security vulnerability.
- A software/firmware condition that creates a credible electrical, equipment, or operational safety risk.

Convenience, code quality preferences, new ideas, cosmetic improvements, and non-critical enhancements are not sufficient grounds for an exception.

## 5. Historical approval gate (superseded)

**No software or firmware modification may begin without the project owner's direct, explicit approval.**

The required sequence is:

1. Stop and document the observed problem, reproduction steps, logs, measurements, and evidence.
2. Explain why the issue meets an exceptional-change criterion and why it cannot be resolved through hardware, configuration, or procedure.
3. Identify the exact proposed files/components, the smallest proposed change, affected interfaces, risks, and rollback plan.
4. Obtain direct approval from the project owner for that specific change and scope.
5. Implement only the approved minimum change on a separate branch.
6. Run relevant regression tests and record results.
7. Present the diff and evidence for review. Do not merge, release, deploy, or flash the changed firmware without the required explicit approval for that action.

Approval for investigation, code review, diagnosis, or testing is **not** approval to modify. Approval for one change does not authorize adjacent changes or future changes.

If approval is absent, ambiguous, or not specific to the proposed change, the change must not proceed.

## 6. Repository and release controls

- Treat the current V1 platform and firmware versions as the controlled baseline; record their exact commit/tag/build identifiers in the hardware test record before testing.
- Do not push changes directly to the protected/default branch.
- Do not merge a pull request containing frozen-scope changes without the project owner's explicit approval.
- Do not deploy platform changes, run production migrations, replace installers, or flash updated device firmware during the freeze without the applicable explicit approval.
- Keep experimental work out of the V1 production baseline.
- Preserve the ability to reproduce the tested hardware/software combination.
- A documentation-only change is permitted if it does not modify executable code, firmware, configuration defaults, interfaces, or release behavior.

## 7. Test and defect handling

When a test fails:

- Preserve the current baseline and test evidence.
- Record the hardware revision, component models, firmware/build identifiers, platform version, wiring state, test conditions, and observed result.
- Determine whether the cause is hardware, wiring, power, configuration, procedure, or frozen software/firmware.
- Do not silently patch software or firmware to make a test pass.
- If a critical software/firmware defect is suspected, submit an exception proposal under Section 5.
- A test pass on one setup does not automatically establish full-system acceptance or V1 release readiness.

## 8. Safety stop

This freeze must never be interpreted as an instruction to continue unsafe operation. If a credible safety risk is observed, stop the affected test, isolate power where safe to do so, preserve evidence, and report the issue. Safety containment and diagnosis do not authorize an unapproved software/firmware change.

## 9. V1 release exit

The freeze remains active until the project owner explicitly declares BIO-EMS V1 released. Before that declaration, the project should have documented evidence for:

- Approved hardware configuration and bill of materials.
- Main and SIM assembly and wiring.
- Sensor accuracy/consistency and communications reliability.
- Power integrity, backup transfer, and required autonomy tests, **if the optional central backup is fitted**.
- GSM/notification behavior where included in V1 acceptance.
- Full-population integration and sustained operation.
- Recovery, fault handling, and installation/operation procedures.
- The exact released hardware, firmware, and platform baseline.
- Open issues, limitations, and acceptance disposition.

Passing an individual test, merging documentation, or completing a software build does not by itself release V1.

## 10. Mandatory instruction for contributors and AI-assisted work

Before carrying out any BIO-EMS task during this phase, contributors and AI assistants must check this policy.

When a request could be interpreted as either inspection or modification, default to **inspection only**. Clearly distinguish:
- **Inspect / diagnose:** allowed.
- **Test / collect evidence:** allowed.
- **Documentation-only update:** allowed when it does not change system behavior.
- **Platform / software / firmware modification:** prohibited without prior, direct, explicit project-owner approval.
- **Merge / deploy / release / firmware flash:** requires its own applicable explicit approval.

If a requested task conflicts with this policy, pause and ask for approval rather than proceeding.

---

**Controlling principle:** Keep the BIO-EMS platform and firmware stable while the first device is being built and tested. Change them only for a proven critical necessity and only after the project owner's direct approval.
