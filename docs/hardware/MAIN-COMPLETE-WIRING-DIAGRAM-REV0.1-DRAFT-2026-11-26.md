# BIO-EMS MAIN — Complete Wiring Diagram and Terminal Schedule

**Revision:** 0.1 — Draft for physical assembly and staged measurement  
**Date:** 2026-11-26  
**Status:** ENGINEERING DRAFT — NOT RELEASED FOR ENERGISING  
**Branch:** audit/repository-reconciliation-2026-11-26

> Working assumption requested by owner: use the current documented design intent to prepare the complete wiring plan, then verify every connection by continuity, polarity, voltage, current, and signal measurements during assembly. Treating a connection as correct for drawing purposes does not mean it has passed a physical test or authorize energising it before applicable safety checks.

## 1. Controlling sources and rules

This drawing reconciles:
- MAIN-FULL-SYSTEM-WIRING-SCHEDULE-REVIEW-2026-11-24.md
- MAIN-HARDWARE-ASSEMBLY-CHECKPOINT-2026-11-24.md
- MAIN-SIM-FOLDED-RS485-BUILD-AND-TEST-2026-11-05.md Rev 0.2
- wiring-reference/01-main-power.svg, retaining P-wire numbering only where not superseded.

The old 20-Oct LS1 signal route and old single-SIM J1/J2 mapping are superseded. LS1 is excluded. The 4-port proprietary CAT6 folded-bus schedule controls J1–J4 and X1–X4. No firmware, software, GPIO, protocol, or operating-behavior change is made.

## 2. Overall topology

```mermaid
flowchart TB
  PS["PS1 S-72-24 / 24V 3A"] --> P24["Protected +24V distribution TB-24"]
  PS --> Z0["DC 0V distribution TB-0V"]
  P24 --> F1["U1 branch protection HOLD"] --> U1["U1 LM2596 / 5.00V"]
  P24 --> F2["U2 branch protection HOLD"] --> U2["U2 XL4015 / 4.00V"]
  U1 --> T5["5V distribution TB-5V"] --> MC1["ESP32-S3 + 44-pin base"]
  U1 --> SD["HW-125 MicroSD"]
  U2 --> GSM["SIM800L + local capacitors"]
  P24 --> FJ["Four individually protected 24V branches"] --> J["J1–J4"] --> X["X1–X4"] --> SIM["SIM-D4 × 4 / local 5V converters"]
  P24 --> FF["Fan branch HOLD"] --> FAN["24V exhaust fan / planned"]
  P24 --> FA["Siren branch HOLD"] --> RELAY["Relay + silence switch"] --> SIR["24V siren"]
  Z0 --> MC1
  Z0 --> SD
  Z0 --> GSM
  Z0 --> J
```

TB-24, TB-0V and TB-5V are proposed ordinary screw-terminal distribution strips, not existing PCB terminals or DIN-rail devices. Select their physical terminal capacity/current rating to match the actual conductors and loads.

## 3. Ordinary terminal-block schedule

### TB-24 — protected +24V distribution

| Terminal | Connection |
|---|---|
| 24-01 | PS1 +V after main DC protection — distribution input |
| 24-02 | U1 branch fuse output → U1 IN+ (P01) |
| 24-03 | U2 branch fuse output → U2 IN+ (P03) |
| 24-04 | J1 branch fuse output → J1 contacts 5 and 6, paralleled |
| 24-05 | J2 branch fuse output → J2 contacts 5 and 6, paralleled |
| 24-06 | J3 branch fuse output → J3 contacts 5 and 6, paralleled |
| 24-07 | J4 branch fuse output → J4 contacts 5 and 6, paralleled |
| 24-08 | Fan branch fuse output → fan positive; planned only |
| 24-09 | Siren branch fuse output → relay COM; F7 rating HOLD |
| 24-10 | Spare / insulated test point |

Branch fuse holders are upstream of the outgoing terminals. Final fuse ratings are not selected. PS1 is rated 24V/3A; the simultaneous load must remain within its qualified capacity. Branch fuse ratings do not represent permissible PSU load.

### TB-0V — DC return distribution

| Terminal | Connection |
|---|---|
| 0V-01 | PS1 -V / 0V incoming |
| 0V-02 | U1 IN- (P02) |
| 0V-03 | U2 IN- (P04) |
| 0V-04 | U1 OUT- / MC1 common reference (P06) |
| 0V-05 | J1 contacts 7 and 8, paralleled |
| 0V-06 | J2 contacts 7 and 8, paralleled |
| 0V-07 | J3 contacts 7 and 8, paralleled |
| 0V-08 | J4 contacts 7 and 8, paralleled |
| 0V-09 | GSM1/U2 OUT- return (P12); short local modem return |
| 0V-10 | SD1 GND (P08) |
| 0V-11 | RTC1 GND (T02) |
| 0V-12 | W5500 GND (E05); only after its power/IO HOLD is resolved |
| 0V-13 | Relay module GND; only after module compatibility is verified |
| 0V-14 | Fan negative; planned |
| 0V-15 | Siren negative / return; confirm polarity/nameplate |
| 0V-16 | Spare / insulated test point |

HW-519 logic-side GND uses the Main DC 0V reference through its logic supply/reference wiring. The owner measured continuity between the module's logic-side GND and bus-side GND while the module was isolated. Do not add a jumper between those two module terminals. This does not approve a DC-GND-to-PE bond. PE remains separate.

### TB-5V — regulated Main 5V distribution

| Terminal | Connection |
|---|---|
| 5V-01 | U1 OUT+ after measured 5.00V — incoming |
| 5V-02 | MC1 expansion base designated 5V input (P05) |
| 5V-03 | SD1 HW-125 VCC (P07) |
| 5V-04 | Relay module VCC; only after exact module/input compatibility check |
| 5V-05 | Spare / insulated test point |

Do not connect HW-519 VCC to TB-5V by default. Its logic supply and UART levels remain HOLD; old P09/P10 is superseded.

## 4. Retained power wire schedule

| Wire | From | To | Condition |
|---|---|---|---|
| P01 | TB-24-02 after U1 branch fuse | U1 IN+ | 24V |
| P02 | TB-0V-02 | U1 IN- | 0V |
| P03 | TB-24-03 after U2 branch fuse | U2 IN+ | 24V |
| P04 | TB-0V-03 | U2 IN- | 0V |
| P05 | U1 OUT+ 5.00V | TB-5V-01 then MC1 5V | Verify voltage and base terminal |
| P06 | U1 OUT- | TB-0V-04 / DC 0V reference | Verify converter topology |
| P07 | TB-5V-03 | SD1 VCC | 5V |
| P08 | TB-0V-10 | SD1 GND | 0V |
| P09/P10 | Not assigned | HW-519 VCC/GND | HOLD; do not copy old 5V feed |
| P11/P12 | U2 OUT+ 4.00V / OUT- | GSM1 VCC/GND | SIM800L only; burst test required |
| P13/P14 | GSM1 VCC/GND | C1 1000uF low-ESR (+/-) | Close to modem; observe polarity |
| P21/P22 | GSM1 VCC/GND | C2 100nF ceramic | In parallel with C1 |
| P15/P16 | TB-24-04 / TB-0V-05 | J1 contacts 5/6 and 7/8 | Updated 4-port map, not old J1.1/J1.2 |
| P17/P18 | SIM cable contacts 5/6 and 7/8 | Local SIM U3 IN+ / IN- | SIM-side |
| P19/P20 | Local SIM U3 5V / 0V | Nano 5V/GND, SIM interface reference, probe rails | SIM-side only |

P15/P16 retain historic wire IDs but now serve the 4-port cable contacts 5–8, not the obsolete two-wire J1.1/J1.2 map.

## 5. J1–J4 and X1–X4 — proprietary 8-contact CAT6

Each J port maps one-to-one to its matching X strip, preserving contact number and function. X1–X4 are ordinary 8-way screw-terminal strips.

| Contact | CAT6 conductor | Function | Mapping |
|---:|---|---|---|
| 1 | Blue | RS485 A forward | Jx.1 → Xx.1 |
| 2 | White/Blue | RS485 B forward | Jx.2 → Xx.2 |
| 3 | Orange | RS485 A return | Jx.3 → Xx.3 |
| 4 | White/Orange | RS485 B return | Jx.4 → Xx.4 |
| 5 | Green | +24V | Jx.5 → Xx.5, protected branch |
| 6 | White/Green | +24V parallel | Jx.6 → Xx.6 |
| 7 | Brown | 0V | Jx.7 → Xx.7 |
| 8 | White/Brown | 0V parallel | Jx.8 → Xx.8 |

Mandatory label: **BIO-EMS 24V — NOT ETHERNET**. This is not a standard Ethernet/RJ45 pinout. Verify connector contact numbering by meter; never infer from viewing orientation. Connector rating, cable gauge, voltage drop, and strain relief remain to be qualified.

### Folded RS485 links

```mermaid
flowchart LR
  MAIN["Main HW-519 A/B"] --> X1["X1 / SIM1 A-B node"]
  X1 -->|L12 DPST| X2["X2 / SIM2 A-B node"]
  X2 -->|L23 DPST| X3["X3 / SIM3 A-B node"]
  X3 -->|L34 DPST| X4["X4 / SIM4 A-B node"]
  X1 -.-> S1["SIM1 HW-519 A/B tap"]
  X2 -.-> S2["SIM2 HW-519 A/B tap"]
  X3 -.-> S3["SIM3 HW-519 A/B tap"]
  X4 -.-> S4["SIM4 HW-519 A/B tap"]
```

At each SIM, join forward and return A at a short local A node; join forward and return B at a short local B node; connect that SIM's HW-519 A/B tap to the local nodes.

| Link | DPST pole A | DPST pole B |
|---|---|---|
| L12 | X1.3 ↔ X2.1 | X1.4 ↔ X2.2 |
| L23 | X2.3 ↔ X3.1 | X2.4 ↔ X3.2 |
| L34 | X3.3 ↔ X4.1 | X3.4 ↔ X4.2 |

| Active SIM count | L12 | L23 | L34 | End selector |
|---:|---|---|---|---|
| 1 | OFF | OFF | OFF | T1 |
| 2 | ON | OFF | OFF | T2 |
| 3 | ON | ON | OFF | T3 |
| 4 | ON | ON | ON | T4 |

Initial commissioning: SIM1 only, all links OFF, T1, Nano address 1. Start/end termination values remain subject to actual cable/transceiver specifications; 100Ω is provisional only. Do not terminate every SIM.

## 6. Main signal wiring

### MC1 — ESP32-S3 + Wonjiz 44-pin expansion

| Wire | MC1 signal | Destination |
|---|---|---|
| R-U1 | GPIO17 TX | Main HW-519 R4 RXD/input |
| R-U2 | Main HW-519 R4 TXD/output | GPIO18 RX |
| R-GND | MC1/DC common GND | HW-519 logic-side GND; supply/logic level HOLD |
| S01 | GPIO4 MOSI | HW-125 MOSI |
| S02 | HW-125 MISO | GPIO5 MISO |
| S03 | GPIO6 SCK | HW-125 SCK |
| S04 | GPIO7 CS | HW-125 CS |
| T01 | 3V3 | DS3231 VCC (proposed) |
| T02 | GND | DS3231 GND |
| T03 | GPIO8 SDA | DS3231 SDA |
| T04 | GPIO9 SCL | DS3231 SCL |
| E01 | GPIO11 MOSI | W5500 MOSI |
| E02 | W5500 MISO | GPIO13 MISO |
| E03 | GPIO12 SCLK | W5500 SCLK |
| E04 | GPIO10 CS | W5500 CS |
| G01 | GPIO14 TX | SIM800L RXD through 1k/5.6k divider |
| G08 | GPIO21 RX | SIM800L TXD through specified 2N2222A inverter |

LS1 is excluded. Do not route Main UART through LS1. Verify actual HW-519 R4 UART input/output levels and supply requirements before attaching ESP32 GPIO. W5500 supply selection and IO compatibility remain HOLD. Do not connect 5V and 3.3V simultaneously. RTC battery charging-path inspection remains pending; do not install CR2032 until reviewed. SIM800L stays on dedicated 4.00V U2 rail only.

## 7. Alarm and fan

- Fan: 24V DC exhaust fan is a planned enclosure feature. Model/current, fuse, wire gauge, filter/grille, airflow and enclosure ingress protection are unresolved. Reserve TB-24-08 and TB-0V-14 only.
- Siren: protected +24V → F7 branch fuse (rating HOLD; 100mA was only a provisional planning candidate) → relay COM → relay NO → maintained Silence switch → siren positive; siren negative → 0V return. Actual buzzer current, relay contact rating, silence-switch DC rating and relay input GPIO remain unresolved. Do not energise on assumed ratings.

## 8. Mounting arrangement — not a drilling template

- Separate PS1/AC compartment from low-voltage electronics using a fixed insulated barrier and covered terminals. AC inlet, fuse, switch, PE bonding, clearances and mains wiring require qualified electrical review.
- Main plate: PS1; U1/U2; TB-24/TB-0V/TB-5V; MC1 and 44-pin base; HW-519; HW-125; DS3231; W5500; SIM800L/capacitors; relay/silence terminals.
- J1–J4 at cable entry; X1–X4 directly below or adjacent to matching J ports. Keep folded RS485 links and DPST selectors adjacent to X strips.
- SIM count/service selectors near J/X area. Preserve access to SIM card, MicroSD and RTC battery. Keep ESP32 antenna area clear.
- Planned fan and filtered inlet are not selected or installed. CP5001 external dimensions are 280×210×130mm; internal usable dimensions and mounting clearances are not confirmed. Do not drill from this document.

## 9. Assembly and measurement sequence

1. Isolate all power; mount and label TB-24, TB-0V, TB-5V, J1–J4 and X1–X4.
2. Point-to-point test each Jx contact to matching Xx contact; check for shorts between contacts.
3. Verify each protected +24V branch and 0V return separately; leave branch fuses removed during wiring.
4. Verify P01–P22 continuity; confirm P09/P10 are not connected to HW-519 5V.
5. Measure U1/U2 outputs unloaded and confirm polarity before connecting MC1 or GSM1.
6. Verify MC1 5V input by board marking; disconnect USB during external power tests.
7. Verify HW-519 R4 logic supply, TX/RX levels and GND references before connecting GPIO17/18.
8. Verify W5500 power path/IO levels; inspect RTC charging path before fitting a backup cell.
9. Check folded-bus continuity and each DPST truth table; configure SIM1 only, links OFF, T1.
10. Verify siren/fan loads and ratings before installing their branch fuses.
11. Energise only one qualified low-voltage branch at a time with suitable current protection; record voltage/current at source and load.
12. Begin SIM1 communications only after its cable, converter, RS485 and power measurements are accepted.

## 10. Verification register

| Item | Status |
|---|---|
| P-wire numbering and destinations | Reconciled in draft; verify continuity physically |
| TB-24 / TB-0V / TB-5V capacity and mounting | Select actual terminal blocks; verify ratings |
| J1–J4 / X1–X4 numbering | Physical continuity test pending |
| CAT6 current/voltage drop | Cable and connector data pending |
| HW-519 isolated GND-to-GND continuity | Owner reports continuity beep; resistance value not recorded |
| HW-519 logic supply / UART levels | HOLD |
| HW-519 system 0V reference topology | HOLD pending circuit review and measurement |
| U1/U2 loaded output and current | Pending |
| W5500 input voltage and IO levels | HOLD |
| DS3231 charging path | HOLD before CR2032 |
| Relay GPIO/input and contact rating | HOLD |
| Siren current / switch rating / F7 | HOLD |
| Fan selection and protection | HOLD |
| Main AC / PE / enclosure safety | Qualified review required |
| Full system acceptance | Not performed |

**Final status:** Complete working wiring draft for assembly planning. Not a release-to-energise drawing, not a certified mains drawing, and not evidence of physical acceptance. Engineering Change Freeze V1 remains ACTIVE.
