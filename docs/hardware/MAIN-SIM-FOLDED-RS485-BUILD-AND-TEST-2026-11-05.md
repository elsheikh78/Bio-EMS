# BIO-EMS MAIN + SIM-D4 — Folded RS485 Build & Test Design

> **Direct-only supersedes this acquisition design.** Historical topology and bench evidence only. Do not use retired wiring, module addresses, BOM or flash instructions for the Direct-only candidate. Use the [current Direct-16 guide](../current/DIRECT-16-DS18B20.md).

**Document:** MAIN/SIM enclosure, interconnect, wiring and staged qualification  
**Revision:** 0.2  
**Date:** 2026-11-05  
**Status:** Engineering build draft — **NOT RELEASED FOR ENERGISING**  
**Applies to:** One MAIN, up to four SIM-D4 modules, four CAT6 home-run cables  
**Related Word drawing:** `BIO-EMS_MAIN_SIM_Folded_RS485_Full_Wiring_Rev0.2_AR.docx` (conversation deliverable; this Markdown file is the repository-readable source record)

> **Important status boundary:** This document records the agreed physical wiring concept and a proposed terminal schedule so the assembly can be wired and measured systematically. It does not claim that the folded cable path, CAT6 power delivery, HW-519 logic levels, termination, biasing, connector ratings, or mains installation have passed physical qualification. Do not energise until the applicable HOLD items and safety checks below are closed.

## 1. Design inputs

| Item | Current design input |
|---|---|
| MAIN enclosure | CP5001, 280 × 210 × 130 mm external dimensions |
| Mounting plate | Electrical PVC; 5 mm is a provisional thickness only |
| SIM enclosure | Not selected; repeat the same SIM-D4 internal layout four times |
| Main controller | ESP32-S3 N16R8 on 44-pin extension/terminal board |
| Main PSU | S-72-24, 24 V / 3 A |
| SIM controller | Arduino Nano V3 |
| SIM sensors | Four independent DS18B20 channels per SIM |
| RS485 interfaces | HW-519 automatic-direction TTL/RS485 modules |
| Expansion | Four SIM ports J1–J4; initial commissioning uses SIM1 only |
| Bus protocol | Shared 9600 baud, 8 data bits, no parity, 1 stop bit (8N1); unique SIM addresses 1–4 |

External enclosure dimensions are not internal mounting dimensions. Measure the CP5001 base, lid clearance, mounting bosses, gasket boundary, connector depth and actual component envelopes before cutting PVC.

## 2. Agreed physical interconnect concept

The agreed concept is a **folded RS485 bus** using four independent CAT6 home-run cables, one from MAIN to each SIM. Each cable carries:
- one twisted pair for forward A/B;
- a second twisted pair for return A/B;
- two conductors paralleled for +24 V;
- two conductors paralleled for 0 V.

At each SIM, the forward and return A conductors are joined at a short A node, and the forward and return B conductors are joined at a short B node. The SIM's HW-519 A/B terminals connect to these same local nodes. In MAIN, DPST switches L12, L23 and L34 connect the return pair from one SIM to the forward pair of the next SIM. The selected final return is terminated using T1/T2/T3/T4.

Conceptual path:

```text
MAIN RS485 → J1 forward pair → SIM1 A/B node → J1 return pair → MAIN X1
MAIN X1 return --L12--> J2 forward → SIM2 node → J2 return → MAIN X2
MAIN X2 return --L23--> J3 forward → SIM3 node → J3 return → MAIN X3
MAIN X3 return --L34--> J4 forward → SIM4 node → J4 return → MAIN X4
```

This makes a continuous electrical path that folds back through the MAIN service panel. It is not four independent RS485 star branches. Keep each SIM's A/B bridge and transceiver tap physically short. The resulting total cable path can be much longer than the physical MAIN-to-SIM distance; the earlier maximum estimate for four 20 m home runs is up to 160 m of forward/return conductor path. This length and topology require actual signal-integrity qualification at 9600 8N1; do not infer success from the diagram alone.

**No RS485 hub is part of this design.** Firmware continues to see one shared multidrop bus with unique Nano addresses.

## 3. CAT6 eight-conductor schedule

Use the same assignment at both ends of each cable. The table describes conductor function, not a standard RJ45/Ethernet pinout.

| Proposed 8-pin connector contact | CAT6 conductor | Function |
|---:|---|---|
| 1 | Blue | RS485 A forward |
| 2 | White/Blue | RS485 B forward |
| 3 | Orange | RS485 A return |
| 4 | White/Orange | RS485 B return |
| 5 | Green | +24 V |
| 6 | White/Green | +24 V, parallel with contact 5 |
| 7 | Brown | 0 V |
| 8 | White/Brown | 0 V, parallel with contact 7 |

- Preserve the cable's twisted pairs; untwist only the minimum length needed at the termination.
- Do not use a standard RJ45 Ethernet connection for this 24 V proprietary cable. Label both ends clearly **BIO-EMS 24V — NOT ETHERNET**.
- Verify the actual contact numbering on the selected 8-pin panel/cable connector with a continuity meter. Do not infer pin numbering from viewing orientation.
- Confirm cable outer diameter, conductor type/gauge, connector clamp/solder-cup range, current rating, creepage/clearance and strain relief before selecting the connector. GX16-8 suitability is not assumed.
- Parallel conductors do not remove the need to calculate current sharing, connector rating and voltage drop.

## 4. MAIN connector and terminal-block mapping

Each external connector maps to its corresponding internal terminal strip:

| Port | Terminal strip | Destination |
|---|---|---|
| J1 | X1 | SIM1 cable |
| J2 | X2 | SIM2 cable |
| J3 | X3 | SIM3 cable |
| J4 | X4 | SIM4 cable |

Repeat contacts 1–8 from Jx to Xx with identical function labels. X1–X4 must be physically labelled and keyed by terminal number and signal name; do not rely on wire colour alone.

Power:
- Contacts 5 and 6 of each J port join the **protected +24 V branch for that port**.
- Contacts 7 and 8 join the DC 0 V return.
- Provide individual branch protection for J1–J4. J2–J4 remain disconnected/disabled during initial SIM1 commissioning.
- Fuse ratings and conductor/connector ratings are **HOLD** until load current, cable resistance, length and worst-case voltage drop are measured/calculated.

## 5. MAIN service-panel switch logic

Each link switch is DPST, with one independent pole for A and one for B. Both conductors of a segment are switched together.

```text
X1 return A (contact 3) -- L12 pole A -- X2 forward A (contact 1)
X1 return B (contact 4) -- L12 pole B -- X2 forward B (contact 2)

X2 return A (contact 3) -- L23 pole A -- X3 forward A (contact 1)
X2 return B (contact 4) -- L23 pole B -- X3 forward B (contact 2)

X3 return A (contact 3) -- L34 pole A -- X4 forward A (contact 1)
X3 return B (contact 4) -- L34 pole B -- X4 forward B (contact 2)
```

Do not use SPST switches that interrupt only A or only B. Verify the actual switch contact arrangement with a continuity meter before wiring. The 2-pole 4-position termination selector must be break-before-make (or otherwise proven not to short adjacent positions during switching).

| Active SIM count | L12 | L23 | L34 | End selector |
|---:|---|---|---|---|
| 1 | OFF | OFF | OFF | T1 |
| 2 | ON | OFF | OFF | T2 |
| 3 | ON | ON | OFF | T3 |
| 4 | ON | ON | ON | T4 |

T1 selects X1 return A/B; T2 selects X2 return A/B; T3 selects X3 return A/B; T4 selects X4 return A/B. The selector connects the end termination across the selected final A/B return pair only. Confirm selector pinout and break-before-make behavior independently before installation.

The Main transceiver connects to X1 forward A/B at the start of the path. The start termination is connected across Main A/B at the actual electrical start point.

## 6. SIM-D4 internal wiring

At each SIM cable entry:

```text
Contact 1 (Blue, A forward) ─┐
                             ├── A NODE ── HW-519 A
Contact 3 (Orange, A return) ┘

Contact 2 (White/Blue, B forward) ─┐
                                   ├── B NODE ── HW-519 B
Contact 4 (White/Orange, B return) ┘

Contacts 5+6 → protected +24 V → local LM2596 → regulated 5 V
Contacts 7+8 → 0 V
Nano D1/TX → HW-519 RXD
Nano D0/RX ← HW-519 TXD
```

- The forward/return bridges must be short, insulated and mechanically secured.
- Confirm A/B terminal markings on each physical HW-519 board. Vendor board revisions may differ; do not assume label polarity from a generic listing.
- Confirm HW-519 supply voltage and TTL-side logic compatibility with the Nano and ESP32 interfaces. Automatic direction means no DE/RE GPIO control is planned.
- Disconnect Nano D0/D1 from HW-519 when programming Nano via USB.

### DS18B20 channels

| Channel | Nano data pin | Pull-up |
|---|---|---|
| CH1 | D2 | Individual 4.7 kΩ from DATA to regulated +5 V |
| CH2 | D3 | Individual 4.7 kΩ from DATA to regulated +5 V |
| CH3 | D4 | Individual 4.7 kΩ from DATA to regulated +5 V |
| CH4 | D5 | Individual 4.7 kΩ from DATA to regulated +5 V |

Each sensor also receives its own VDD and GND branch. Do not combine the four DATA signals onto one Nano pin. Verify the actual probe cable pinout; wire colours alone are not sufficient evidence.

### SIM addressing

| Nano D7 | Nano D8 | SIM address |
|---|---|---:|
| Open | Open | 1 |
| GND | Open | 2 |
| Open | GND | 3 |
| GND | GND | 4 |

Address straps are sampled at boot according to the current firmware. For the first installation, SIM1 is address 1. Every additional SIM must have a unique address.

## 7. Power distribution and electrical cautions

### MAIN
- 220 VAC is routed only through a properly protected, enclosed and earthed mains compartment to the S-72-24. Mains construction, fuse selection, PE bonding, clearances, barriers and strain relief require a qualified electrician and the actual PSU/enclosure specifications.
- S-72-24 24 V output feeds a protected DC distribution point.
- Separate protected branches feed J1–J4, Main LM2596 (5 V logic rail), and XL4015 (4.0 V modem rail where fitted).
- Never apply 24 V directly to ESP32, Nano or HW-519.
- Do not apply 5 V to ESP32 3V3.

### SIM
- 24 V from the CAT6 pair-parallel supply contacts enters a local protected branch.
- Local LM2596 output is adjusted and measured at 5.00 V before Nano/HW-519/sensors are connected.
- Nano power entry must match the exact Nano board/terminal-base power path; do not assume every clone has the same regulator/USB power arrangement.
- GSM is a MAIN load, not a SIM-D4 load in this design. If fitted, SIM800L uses its separately designed 4.0 V high-burst supply, not the 5 V logic rail.

### Voltage-drop qualification
For each cable length, measure:
- Main 24 V at the protected branch;
- voltage at SIM cable entry under representative operating load;
- local LM2596 input and regulated 5 V under load;
- branch current and connector temperature.

Calculate the worst-case cable loop resistance using the actual conductor gauge and length. Confirm 24 V remains within the buck converter's input range at the far end. Confirm connector and cable current ratings. Do not approve CAT6 power use solely because two conductors are paralleled.

## 8. RS485 termination and biasing

The five tested HW-519 modules were reported by the owner to have termination disabled. That observation does not prove the presence/absence of bias resistors or the correct termination value.

- Fit one start termination across A/B at the Main bus start.
- Fit one end termination across A/B at the selected final return point T1–T4.
- Do not terminate every SIM.
- CAT5e/CAT6 commonly has nominal characteristic impedance around 100 Ω; therefore **100 Ω is only a provisional design candidate** if the actual cable datasheet confirms the impedance and the selected transceiver design supports it.
- Do not treat 120 Ω as automatic, and do not install 100 Ω finally until cable and transceiver specifications are checked.
- Bias/fail-safe resistors are a separate function. Inspect the HW-519 and Main transceiver schematics/boards and datasheets first. Add only one appropriately calculated bias network if required; do not blindly add bias resistors to every node.
- With power off and the bus isolated, record resistance between A/B for each module and each assembled switch configuration. A reading near 50 Ω can occur with two 100 Ω terminations in parallel, but it is not a stand-alone pass criterion and depends on the connected circuit.

## 9. Mechanical arrangement and cable ducts

### MAIN CP5001
Functional zones:
1. **Power:** S-72-24, AC barrier/terminals, protected 24 V distribution, LM2596, XL4015.
2. **Controller:** ESP32-S3 + 44-pin base, microSD, RTC.
3. **Communications:** Main HW-519, any verified level interface, GSM and future W5500.
4. **Service:** X1–X4 terminal strips, L12/L23/L34, termination selector and branch protection.
5. **Panel connectors:** J1–J4 and cable glands/strain relief.

Suggested cable duct starting size is 20 × 15 mm, subject to actual wire count and lid-clearance trial. Keep AC physically segregated from low-voltage wiring with a suitable barrier; separate signal/RS485 from switching converter and modem burst-current paths. Do not mount components on the lid.

### SIM-D4
Use consistent zones in every SIM:
- Power entry/protection/LM2596;
- Nano terminal base and HW-519;
- four labelled DS18B20 outputs and individual pull-ups;
- cable strain relief and service access.

SIM enclosure size remains unselected. Choose it only after measuring Nano base, LM2596, HW-519, terminal strips, sensor glands and required bend radii.

## 10. Wire identification

| Function | Suggested internal colour | Permanent label |
|---|---|---|
| +24 V | Red | P24+ |
| 0 V | Black | 0V |
| +5 V | Orange | P5V |
| GSM +4 V | Yellow | P4V-GSM |
| RS485 A | Blue | 485-A |
| RS485 B | White/Blue | 485-B |
| Sensor DATA | Green or dedicated colour | CH01-DATA … CH04-DATA |
| Mains L/N/PE | Per local code | AC-L / AC-N / PE |

Keep CAT6 native pair colours intact and add printed labels at both ends. Example cable/wire IDs: `MAIN-J01-PIN01`, `SIM1-CH01-DATA`, `MAIN-L12-A`.

## 11. Assembly sequence

1. Isolate all power sources. Do not connect mains during mechanical layout.
2. Measure actual internal CP5001 base, lid clearance, mounting points and cable-entry surfaces.
3. Measure each component including terminal bases, plugs, heat sinks and cable bend space.
4. Make a full-size paper layout and check all service clearances.
5. Separate the mains compartment physically; agree protective-earth and fuse implementation with a qualified electrician.
6. Cut and drill the PVC mounting plate only after the paper layout is checked twice.
7. Mount components on suitable standoffs/brackets; do not rely on adhesive alone.
8. Install wire ducts, cable glands, panel connectors and strain relief.
9. Mount X1–X4, L12/L23/L34 and the T selector; label every terminal.
10. Prepare and continuity-test each CAT6 cable separately before plugging in any electronics.
11. Wire one SIM-D4 with its short A/B bridge and local HW-519 tap.
12. Wire the Main start/end termination selector and service switches, but leave termination resistors removable until value approval.
13. Wire protected 24 V branches; leave J2–J4 disabled.
14. Set and measure all DC-DC outputs with loads disconnected.
15. Start with SIM1 only and proceed through the staged test plan.

## 12. Staged measurement and acceptance plan

| Stage | Test | Method / evidence |
|---|---|---|
| 1 | CAT6 pinout | Continuity pin-to-pin; verify no shorts between contacts |
| 2 | Service switch logic | Power off; continuity matrix for L12/L23/L34 and T1–T4 |
| 3 | 24 V distribution | Measure polarity and voltage at J1–J4 without SIM loads |
| 4 | Cable voltage drop | Measure Main source and SIM far-end voltage under representative load; record current |
| 5 | SIM 5 V | Measure LM2596 before Nano, then under operating load |
| 6 | SIM1 RS485 | L12/L23/L34 OFF, T1; record requests, valid replies, timeouts/CRC |
| 7 | SIM2 | L12 ON, T2, unique address 2; repeat measurements |
| 8 | SIM3 | L12+L23 ON, T3, unique address 3; repeat |
| 9 | SIM4 | All links ON, T4, unique address 4; test complete folded path |
| 10 | Endurance/thermal | Run sustained polling; monitor DC-DC, connector and cable temperatures |
| 11 | Fault/recovery | Disconnect/reconnect one SIM segment; verify other nodes and recovery behavior |

For each stage record cable length, Main 24 V, SIM input voltage, local 5 V, branch current, requests, valid replies, timeouts/CRC errors, device address, switch state, selector position, temperature, instrument ID, operator, date and disposition. Do not record PASS from a single successful response.

Suggested record:

| Measurement | SIM1 | SIM2 | SIM3 | SIM4 |
|---|---|---|---|---|
| CAT6 length (m) | ___ | ___ | ___ | ___ |
| Main branch voltage (V) | ___ | ___ | ___ | ___ |
| SIM entry voltage under load (V) | ___ | ___ | ___ | ___ |
| SIM 5 V under load (V) | ___ | ___ | ___ | ___ |
| Branch current (A) | ___ | ___ | ___ | ___ |
| Requests / valid replies | ___ | ___ | ___ | ___ |
| Timeout / CRC errors | ___ | ___ | ___ | ___ |
| Converter/connector temperature | ___ | ___ | ___ | ___ |
| Disposition | PASS/FAIL | PASS/FAIL | PASS/FAIL | PASS/FAIL |

Acceptance thresholds must come from the actual component datasheets and approved project QA procedure. This document does not invent a universal voltage-drop, current, temperature or packet-error limit.

## 13. Mandatory HOLD items before full energisation

- Confirm CAT6 model and nominal impedance from its datasheet; then finalize termination value.
- Confirm exact HW-519 board revision, supply requirements, TTL levels and onboard bias/fail-safe network.
- Verify Main RS485 transceiver electrical limits and interface compatibility with ESP32 GPIO.
- Confirm 8-pin connector contact numbering, cable OD range, current rating and strain relief.
- Calculate CAT6 power-loop resistance/voltage drop at 20 m and simultaneous load; verify fuses and connector ratings.
- Prove the switch truth table and selector break-before-make behavior by continuity testing.
- Confirm SIM Nano power-entry path and LM2596 thermal/load capability.
- Approve AC compartment, PE, mains fuse, clearances and barriers through a qualified electrician.
- Run staged hardware tests. Software build/CI and this drawing do not close physical acceptance.

## 14. Revision and status

| Revision | Date | Change | Status |
|---|---|---|---|
| 0.1 | 2026-11-05 | General enclosure layout and initial wiring outline | Superseded for folded interconnect detail |
| 0.2 | 2026-11-05 | Records four CAT6 home runs, folded RS485 return path, J1–J4/X1–X4, L12/L23/L34, T1–T4, SIM-D4 pinout and staged measurement plan | Engineering draft — not released for energising |

**Source relationship:** this document supersedes the physical expansion interconnect proposal in the 20 October Main/SIM wiring reference for the four-SIM folded-bus concept. Earlier bench pin maps and firmware constraints remain applicable where not explicitly superseded. Current software still uses one shared RS485 bus and unique addresses 1–4. Update this document when cable, connector, board revision, firmware pin map or physical topology changes.
