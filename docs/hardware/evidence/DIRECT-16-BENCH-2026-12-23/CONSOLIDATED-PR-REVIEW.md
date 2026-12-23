# Direct-16 consolidated PR and legacy-branch disposition — 2026-12-23

## Consolidation
The final pilot candidate is [PR #336](https://github.com/elsheikh78/Bio-EMS/pull/336) targeting `main`, still Draft. Before this documentation commit, the head was `f89663c3b8d2f5e8a4e15fbda88019e40682ecd6`, 11 commits ahead of main `e94e8167f242aa1870f375be0764d7f448855dff`, zero behind, 186 changed files. GitHub compare confirmed each former head is an ancestor of the consolidated head with zero behind and respectively 8, 6, 3 and 2 commits ahead:

| PR | Former head | Disposition |
|---|---|---|
| [332](https://github.com/elsheikh78/Bio-EMS/pull/332) | `9ecb48d100e3a394b17bc856fe0d7935f98d5c7f` | Direct-16 architecture retained |
| [333](https://github.com/elsheikh78/Bio-EMS/pull/333) | `5f6d4774a39b896fd694301ad329070710dd0f36` | UART stability retained |
| [334](https://github.com/elsheikh78/Bio-EMS/pull/334) | `2a56af3dfde0dafa83d8f47ccf933096729823af` | Direct-only retirement, platforms, installer retained |
| [335](https://github.com/elsheikh78/Bio-EMS/pull/335) | `433cc290e50eb841568076402177e000a82c533f` | Bench evidence, reviewed diagnostics and source patch retained |

The stack and its historical PR records are preserved; there is no need to merge four incremental PRs and temporarily expose obsolete SIM-D4 acquisition configurations. Consolidation is not a merge or a release.

## Prior evidence and gates
All applicable original stacked PR CI runs passed. Corrected #336 firmware, documentation and Windows Tester jobs passed ([firmware](https://github.com/elsheikh78/Bio-EMS/actions/runs/51436132628), [docs](https://github.com/elsheikh78/Bio-EMS/actions/runs/51436132519), [Tester](https://github.com/elsheikh78/Bio-EMS/actions/runs/51436132679)). Run combined main-target CI on this new candidate head rather than extrapolate from those narrower tests. Physical temperature acquisition (1 and 4 probes), RTC retention and SD initial mount are recorded in the [bench evidence](README.md). Physical Ethernet/Wi-Fi/BLE transport transitions/ACKs and recovery, full population/long cables/faults, SD queue write/replay, GSM/SMS delivery and commissioned Client end-to-end acceptance are still open. Do not merge or publish production packages until these gates and review are accepted.

## Separate audit of PR #331
[PR #331](https://github.com/elsheikh78/Bio-EMS/pull/331) is a draft with 23 changed files and 15 commits, independently based on main. Its seven workflows passed before consolidation. The PR explicitly describes a partially implemented network observer and forbids treating that as complete. Thirteen filenames overlap the later stack, including the Windows workflows, retired Nano packager, installer staging, and Tester app/diagnostics/integrated/operating/network panel. A clean merge is not a semantic guarantee.

| Area | Decision |
|---|---|
| Nano old/new bootloaders and SIM-D4 manifest/staging/discovery | Retired. Do not port or restore. SIM800L modem remains for alarms. |
| Earlier pilot.12 UART diagnostics and verification | Later Direct-specific paths in #333/#334 are authoritative; keep the exact firmware identity and read-only diagnostic behavior, not legacy simscan. |
| Earlier live Client network observer | Complementary post-bind observation, not replacement for current pre-Client network bench. Update for Direct-16, authentication and exact endpoint schema, separate UI, fresh per-probe data and explicit evidence boundaries. Earlier snapshot poller does not prove individual returned ACKs, loss counts or duplicate counts. |
| Installer provenance | Preserve as targeted follow-up: client unsigned build-evidence sourceCommit, Manufacturer Tools source-bound ProductVersion, signed hash/evidence validation and certificate-subject checks. These specific improvements are still absent from the consolidated stack. No new certificate trust action on a customer's machine without separate authorization. |
| Internal verified bundle | Keep deterministic, source-bound artifact validation concept; rewrite around Direct-only Client, Manufacturer, Main and Tester, without Nano artifacts or old branch assumptions. Revalidate all callers and packaging tests. |

Keep #331 separate for selective rework. Do not merge it wholesale or close its unique provenance and post-bind observation work without a replacement. No code from #331 is included solely by this consolidation.

## Scope boundary
Pre-Client Network Bench uses an opt-in APP and evidence mode; its in-RAM offline silence is not SD record replay or SIM800L automatic alarm qualification. Existing delivered bench artifacts are not replaced by retargeting a PR. No change has been made to main or production systems.
