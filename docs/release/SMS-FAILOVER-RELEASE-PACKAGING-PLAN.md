# BIO-EMS SMS Failover — Release Packaging and Acceptance Plan

Status date: 2026-12-01  
Feature branch: `feat/sms-failover-autonomous-main`  
Draft PR: [#325](https://github.com/elsheikh78/Bio-EMS/pull/325)  
Last CI-verified candidate at documentation time: `85ca90b141435f04d7e233be71d824835307cd11`

## 1. Purpose

This plan records the release work required after the SMS Failover changes. Passing CI is necessary but is not release approval. All distributable platform packages must be rebuilt from one approved release commit, verified, inventoried and retained together. Publication/deployment remains a separate gated activity.

## 2. Verified status at documentation time

All seven GitHub Actions workflows succeeded on candidate commit `85ca90b141435f04d7e233be71d824835307cd11`:

- CI (Backend, Frontend and Company Cloudflare pilot gates)
- Security operations
- ESP32-S3 Firmware
- Documentation integrity
- Standalone Hardware QC Tester
- Windows Manufacturer Tools
- Internal Windows Setup

The Internal Windows Setup workflow also completed its automated install/repair/recovery/update checks and uploaded its internal Setup artifact. Refer to the [workflow run](https://github.com/elsheikh78/Bio-EMS/actions/runs/46596965869) and [CI run](https://github.com/elsheikh78/Bio-EMS/actions/runs/46596965687).

These results do **not** prove physical HQT-5 acceptance, SIM800L field performance, handset delivery, or deployment readiness. The PR remains Draft and unmerged. No package is approved for production release solely by virtue of these CI results.

## 3. Package inventory — required release outputs

The release owner must map each item to its actual build workflow/artifact and confirm whether it is independently distributable or embedded in another package. Do not create a duplicate package if the component is already bundled; record the containing artifact and version instead.

| Platform / component | Required output | Verification / release evidence |
|---|---|---|
| Windows Manufacturer / Server | Updated signed offline Setup EXE | Signature verification, clean install, health check, Repair and upgrade path |
| Windows Client | Updated client installer/update package, if independently shipped | Install/update test and version check |
| Backend | Production build/package or the exact deployable server artifact | Build, migration compatibility, configuration and deployment manifest |
| System Owner UI | Production web build, normally delivered with the Platform deployment | Build and smoke test against the matching Backend |
| Client Viewer UI | Production web build, normally delivered with the Platform deployment | Build and smoke test against the matching Backend |
| ESP32-S3 Main | Firmware binary package plus manifest | Correct target/config, checksum, version and controlled flash/rollback procedure |
| SIM-D4 Nano | Firmware binary package plus manifest | Correct board/bench target, checksum and hardware verification |
| Hardware QC Tester | Updated Windows EXE/package containing HQT-5 support | Version check, launch test and HQT-5 procedure verification |
| Documentation | Installation, operation, upgrade, recovery and HQT-5 guides | Documentation integrity and version consistency |
| Unified release bundle | ZIP or equivalent release directory containing approved distributables and inventory | Reproducible contents, checksums, signatures and release notes |

### Scope notes

- The Company Cloudflare Viewer is not part of the SMS Failover control plane and was not changed by this feature. Do not package or deploy it as a changed component unless a separately approved change requires it.
- Do not imply that a backend/UI artifact is independently shipped if the actual deployment model bundles it into the Windows Setup or another Platform package.
- Firmware artifacts built by CI are candidate outputs until tied to the final release commit and accepted under the hardware test procedure.
- Keep Pilot and Production artifacts explicitly distinguished. Do not substitute a bench firmware image for a governed pilot image.

## 4. Single-commit and versioning rules

1. Select one release commit only after code review and HQT-5 acceptance.
2. Build every package from that exact commit; record full commit SHA in the release manifest.
3. Use one coherent product release version across the release set, while retaining component-specific versions where required.
4. Record build workflow/run IDs, artifact names, target hardware/OS, build date, package size, SHA-256 and signature status.
5. Verify that installer-embedded firmware and separately supplied firmware artifacts are byte-identical where the manifest says they represent the same build.
6. Do not hand-edit binaries or manifests after build. Any source or packaging change requires a new commit and a complete affected build/test cycle.
7. Retain prior approved packages and document upgrade/rollback compatibility.

## 5. Required packaging sequence

1. Freeze the candidate after review and HQT-5 acceptance; do not merge or publish while acceptance is incomplete.
2. Choose and record the release version and exact source commit.
3. Run all required CI workflows on that exact commit.
4. Generate Backend and both UI production outputs using the repository's governed build/deployment path.
5. Generate the signed Windows Setup and any independently shipped Windows Client package.
6. Generate the governed ESP32-S3 Main and SIM-D4 Nano firmware packages.
7. Generate the Hardware QC Tester package with the HQT-5 procedure/version.
8. Collect current installation, operating, recovery, upgrade and HQT-5 documentation.
9. Assemble the unified release directory/ZIP and machine-readable manifest.
10. Verify signatures, SHA-256 checksums, versions, artifact completeness and installer contents.
11. Run clean-install, upgrade/Repair and recovery smoke tests using the assembled release set.
12. Obtain release approval; only then perform the separately authorized merge, publication and deployment steps.

## 6. Release manifest — minimum fields

Each release bundle must contain a manifest with:

- Product release version and release status (candidate / accepted / published)
- Full source commit SHA and branch/tag
- Build workflow names, run IDs and artifact identifiers
- Component name, version, filename, target platform/hardware
- File size and SHA-256 checksum
- Digital signature status, signer identity/certificate thumbprint and verification result where applicable
- Included firmware target and whether it is Pilot, Production or bench-only
- Database migration range and compatibility notes
- Minimum supported previous version and upgrade/rollback notes
- HQT-5 acceptance record reference, tester version, date and outcome
- Known limitations and release notes

## 7. HQT-5 physical acceptance gate

Before release approval, execute and record HQT-5 on the actual Main + SIM800L + SIM-D4/hardware configuration. At minimum cover:

- Warning and Critical alarm behavior and configured delays
- No SMS while an authenticated Platform application acknowledgement is available
- SMS failover only after all enabled Platform paths are unavailable for the configured outage delay
- Platform recovery suppression/cancellation behavior
- Modem submission ambiguity handling; no blind resend
- Reboot persistence and duplicate suppression
- SD alarm-state and SMS journal integrity, corruption and capacity fail-closed behavior
- Platform-side Main STALE/OFFLINE and ONLINE recovery notification behavior
- Actual handset receipt, recorded separately from modem `MODEM_ACCEPTED`
- Power rail stability during SIM800L transmit bursts, SIM registration/coverage, antenna and SIM credit

Record serial numbers, firmware versions, tester version, wiring/power configuration, test evidence and pass/fail for every case. A CI pass cannot replace this physical qualification.

## 8. Explicit release gates and non-goals

- **Build & Package** may be prepared and validated in parallel with HQT-5, but outputs remain internal candidate artifacts.
- **Release & Deployment** is a separate approval step after HQT-5 and package verification.
- Keep PR #325 Draft and unmerged until the owner explicitly authorizes the next transition.
- Do not modify `main`, unrelated Cloudflare resources, the Company Cloudflare Viewer, or unrelated projects as part of this packaging plan.
- Do not change firmware behavior during packaging without explicit authorization and a new review/test cycle.
- Do not claim successful handset delivery from `MODEM_ACCEPTED`; it indicates modem/network acceptance only.

## 9. Current next actions

1. Execute HQT-5 on real hardware and capture the acceptance evidence.
2. Confirm the repository's actual artifact names and which Windows/Backend/UI components are independently distributed versus bundled.
3. Add/verify a release workflow that packages every required distributable from one commit and emits the manifest/checksums.
4. Build and inspect the complete candidate release bundle.
5. Keep publication/deployment blocked pending explicit approval.

## 10. Main ESP32-S3 reproducible-build gate — added 2026-12-01

A candidate audit found that the Internal Windows Setup, dedicated ESP32-S3 workflow and Hardware Tester each compiled the same Main source/version independently and produced different bootloader/application hashes. The partition-table hash matched. The root cause was the ESP-IDF reproducible-build option being disabled by default, allowing build-time/path metadata to vary between jobs.

The feature branch now enables `CONFIG_APP_REPRODUCIBLE_BUILD=y`. The governed firmware packager rejects generated configurations without the option and records `reproducibleBuild: true` in the firmware manifest. Windows Setup staging and Hardware Tester package loading also fail closed unless that evidence is present. The Hardware Tester package includes the original Main firmware manifest and verifies that its flash offsets and SHA-256 values exactly match the embedded Main images.

**Acceptance is not complete until fresh artifacts from all three workflows on the same PR merge commit have identical SHA-256 values for all three flash images** (bootloader at 0x0, partition table at 0x8000, application at 0x10000). If any hash differs, stop packaging and investigate; do not select one image by preference. Previously generated mismatching artifacts must not be flashed or used for release.

This change affects build reproducibility and package validation only; it does not change Main firmware runtime logic. The A/B maintenance image remains isolated and bench-only.
