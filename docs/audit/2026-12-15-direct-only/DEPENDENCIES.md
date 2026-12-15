# Dependency scan, 15 December 2026

Method: `npm audit --omit=dev --json` in the following package roots on
the Direct-only audit input; counts are registry package entries including
transitive effects, not unique vulnerabilities, confirmed exploits or a
statement about a particular deployed APK. Runtime reachability has not been
assessed for all entries. Registry results are date-sensitive.

| Package root | Critical | High | Moderate | Low |
| --- | ---: | ---: | ---: | ---: |
| backend | 0 | 2 | 0 | 0 |
| frontend | 0 | 1 | 1 | 0 |
| company-cloud | 0 | 0 | 0 | 0 |
| company-mobile | 14 | 25 | 9 | 1 |
| mobile | 15 | 26 | 9 | 1 |

Backend findings include MQTT's WebSocket dependency; frontend findings
include React Router. Mobile findings propagate through the Expo/React Native
dependency set; reachability and release tooling versus app runtime must be
checked before estimating impact. No blind audit-fix or forced major upgrades were performed. The follow-up
lockfiles use the compatible MQTT WebSocket override `ws 8.23.0` and
`react-router-dom 7.18.5`. Rechecks on these locks returned **zero**
entries for backend and frontend. The mobile results remain open; do not
upgrade Expo/React Native fragments independently of a supported SDK plan.

The separate Windows vendor inputs are governed by a pinned HTTPS/checksum
lock. Pinning and successful hash verification do not establish absence of
advisories. The firmware IDF and Arduino QC dependency lines have compile
and packaging checks; they were not fed into the npm-only report. A full
production component inventory and vendor advisory review remains open.
