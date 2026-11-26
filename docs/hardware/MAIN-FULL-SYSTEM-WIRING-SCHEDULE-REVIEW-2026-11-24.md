# BIO-EMS MAIN — Full-System Wiring Schedule Review

**Date:** 2026-11-24  
**Revision:** 0.1  
**Status:** Engineering review record — **NOT RELEASED FOR ENERGISING**  
**Scope:** Main controller, power distribution, peripheral interfaces, alarm circuit, and four SIM-D4 folded-RS485 ports.

## 1. Purpose and source hierarchy

This file records the engineering review behind the English Word working schedule `BIO-EMS_MAIN_Full_System_Wiring_Schedule_Rev0.3_DRAFT.docx`. It is a repository-readable status and wiring-review record, not a claim that the Word schedule or physical assembly has passed qualification.

Sources reviewed:
- `docs/hardware/MAIN-SIM-FOLDED-RS485-BUILD-AND-TEST-2026-11-05.md`, Revision 0.2 — primary four-SIM folded-RS485 physical design.
- `docs/hardware/MAIN-HARDWARE-ASSEMBLY-CHECKPOINT-2026-11-24.md` — current owner-confirmed component decisions and pending checks.
- `docs/hardware/MAIN-SIM-WIRING-REFERENCE-2026-10-20.md` — retained peripheral wiring schedule, subject to reconciliation with the newer checkpoint.
- `firmware/site-controller-esp32s3/README.md` and `main/Kconfig.projbuild` — existing firmware interface/pin defaults.
- `ENGINEERING_CHANGE_FREEZE_V1.md` — controlling engineering change policy.

Where the sources disagree or leave a detail unresolved, this record preserves the HOLD. It does not silently select a wiring interpretation.

## 2. Engineering controls

- BIO-EMS V1 Engineering Change Freeze remains ACTIVE.
- No firmware, software, GPIO assignment, protocol, or platform change is authorized.
- Physical inspection, wiring review, measurement, testing, diagnosis, and accurate documentation may proceed.
- A design statement is not proof of physical implementation or acceptance.
- Mains wiring, PE bonding, AC fusing, clearances, enclosure segregation, and strain relief require qualified electrical review.
- Do not energise an affected circuit while its applicable HOLD or safety review remains open.

## 3. Main system architecture — current recorded intent

| Block | Recorded intent | Status |
|---|---|---|
| PS1 | S-72-24, 24 V / 3 A, existing supply | Model confirmed by owner; AC/PE review and branch protection open |
| U1 | Main LM2596, regulated 5.00 V | Output and loaded rail measurement open |
| U2 | XL4015, regulated 4.00 V for SIM800L only | GSM burst capability and loaded voltage open |
| MC1 | ESP32-S3 DevKitC-1 on Wonjiz 44-pin expansion board | 5 V input architecture agreed; exact terminals need physical confirmation |
| RS1 | HW-519 R4 Main RS485 interface | Actual logic supply/levels and GND topology unresolved |
| SD1 | HW-125 MicroSD adapter | Owner-supplied specification states 4.5–5.5 V input, onboard 3.3 V LDO and level conversion; verify actual board |
| RTC1 | DS3231 V959 | Proposed 3.3 V/I2C; backup battery path inspection pending |
| ETH1 | Standard blue W5500 breakout visually identified from owner photos (HR911105A MagJack, 25 MHz crystal, 1117C regulator, 2×5 header) | Provisional SPI mapping: GPIO12/SCLK, GPIO11/MOSI, GPIO13/MISO, GPIO10/SCS; power path, regulator input and IO-level compatibility remain HOLD |
| GSM1 | SIM800L | Separate 4.00 V burst rail and specified UART conditioning; hardware tests open |
| Alarm | 5 V relay module, maintained silence switch, 24 V siren | GPIO/input compatibility, contact ratings and siren current unresolved |
| SIM ports | J1–J4 and X1–X4, four CAT6 home runs | Folded-bus draft only; initial commissioning SIM1 only |

## 4. Main power distribution — do not infer fuse ratings

| Source | Destination | Rail | Status / condition |
|---|---|---:|---|
| Protected PS1 +24 V / PS1 0 V | U1 LM2596 input | 24 V | Independent protected branch; fuse rating HOLD |
| Protected PS1 +24 V / PS1 0 V | U2 XL4015 input | 24 V | Independent protected branch; fuse rating HOLD |
| U1 output | MC1 designated 5 V and GND | 5.00 V | Confirm physical expansion-board markings; USB disconnected during external power test |
| U1 output | HW-125 VCC/GND | 5.00 V | Only after confirming actual adapter matches the stated HW-125 specification |
| U2 output | SIM800L VCC/GND | 4.00 V | SIM800L only; verify at modem during transmission |
| Protected 24 V branches | SIM-D4 ports J1–J4 | 24 V | Individual branch protection; cable current and voltage drop must be qualified |
| Protected 24 V siren branch | Relay COM/NO → silence switch → siren | 24 V | Fuse, wire and switch ratings await siren current/inrush and relay datasheet |

The 4.00 V XL4015 rail is not for SIM-D4 modules. Each SIM-D4 has its own local LM2596 to generate 5 V. No final fuse values, conductor sizes, or connector current ratings are established by this record.

## 5. Four-port folded RS485 — source-defined physical concept

The 5 November Rev 0.2 design specifies four independent CAT6 home-run cables. Each cable carries:
- One twisted pair for forward RS485 A/B.
- One twisted pair for return RS485 A/B.
- Two conductors paralleled for +24 V.
- Two conductors paralleled for 0 V.

### 5.1 Eight-contact proprietary cable schedule

| Contact | CAT6 conductor | Function |
|---:|---|---|
| 1 | Blue | RS485 A forward |
| 2 | White/Blue | RS485 B forward |
| 3 | Orange | RS485 A return |
| 4 | White/Orange | RS485 B return |
| 5 | Green | +24 V |
| 6 | White/Green | +24 V, paralleled with contact 5 |
| 7 | Brown | 0 V |
| 8 | White/Brown | 0 V, paralleled with contact 7 |

This is a proprietary BIO-EMS 24 V cable schedule, **not** a standard Ethernet/RJ45 pinout. Label both ends **BIO-EMS 24V — NOT ETHERNET**. Verify connector contact numbering and cable continuity with a meter; never infer numbering from connector viewing orientation. Connector model suitability, contact rating, cable gauge, voltage drop and strain relief remain HOLD.

### 5.2 Main connector mapping

| External port | Internal terminal strip | Destination |
|---|---|---|
| J1 | X1 | SIM-D4 #1 |
| J2 | X2 | SIM-D4 #2 |
| J3 | X3 | SIM-D4 #3 |
| J4 | X4 | SIM-D4 #4 |

Repeat contacts 1–8 from Jx to Xx with identical signal labels. Contacts 5/6 are the protected +24 V branch for that port; contacts 7/8 are the 0 V return. J2–J4 remain disconnected/disabled during initial SIM1 commissioning.

### 5.3 Folded bus and DPST service links

The bus is one continuous folded RS485 path, not four independent star branches and not an RS485 hub. At each SIM, join forward and return A conductors at a short local A node, and forward and return B conductors at a short local B node. The SIM HW-519 A/B tap connects to those local nodes. Keep these bridges and transceiver taps physically short.

| Link | Pole A | Pole B |
|---|---|---|
| L12 | X1 return A (contact 3) ↔ X2 forward A (contact 1) | X1 return B (contact 4) ↔ X2 forward B (contact 2) |
| L23 | X2 return A (contact 3) ↔ X3 forward A (contact 1) | X2 return B (contact 4) ↔ X3 forward B (contact 2) |
| L34 | X3 return A (contact 3) ↔ X4 forward A (contact 1) | X3 return B (contact 4) ↔ X4 forward B (contact 2) |

Each link is DPST: A and B switch together. Verify the exact physical switch truth table with a continuity meter.

| Active SIM count | L12 | L23 | L34 | End selector |
|---:|---|---|---|---|
| 1 | OFF | OFF | OFF | T1 |
| 2 | ON | OFF | OFF | T2 |
| 3 | ON | ON | OFF | T3 |
| 4 | ON | ON | ON | T4 |

Initial build/commissioning: SIM1 only, L12/L23/L34 OFF, selector T1, Nano address 1. Add SIM2–SIM4 progressively only after staged evidence review.

### 5.4 Termination and biasing

- One start termination belongs across A/B at the actual Main bus start.
- One end termination belongs across the selected final A/B return pair, selected by T1/T2/T3/T4.
- Do not terminate every SIM.
- The Rev 0.2 design identifies 100 Ω only as a provisional candidate if the actual CAT5e/CAT6 cable datasheet confirms nominal impedance and the selected transceiver design supports it.
- 120 Ω is not an automatic default in this design.
- Bias/fail-safe is separate from termination. Inspect the actual HW-519 and Main transceiver circuitry before adding any bias network; do not add bias resistors at every node.
- The five HW-519 modules previously reported by the owner as having termination disabled do not establish whether bias resistors are present or what termination is appropriate.
- Record A/B resistance with power off and the bus isolated; a reading near 50 Ω can result from two 100 Ω terminations in parallel but is not a standalone pass criterion.

The physical pinout of the R16 2P4T selector, COM1/COM2 lug numbers and break-before-make behavior must be mapped on the actual part. T1 selects X1 return A/B; T2 X2; T3 X3; T4 X4. Do not assign lug numbers from an assumed selector layout.

## 6. Main peripheral GPIO schedule — existing mapping only

| Interface | ESP32-S3 pin | Peripheral | Qualification note |
|---|---|---|---|
| Main RS485 UART1 | GPIO17 TX | HW-519 path | Existing source mapping; exact level-conversion topology is unresolved |
| Main RS485 UART1 | GPIO18 RX | HW-519 path | Existing source mapping; verify input/output levels before connection |
| SD SPI3 | GPIO4 MOSI | HW-125 MOSI | Verify physical module and level conversion |
| SD SPI3 | GPIO5 MISO | HW-125 MISO | Verify ESP32-safe output level |
| SD SPI3 | GPIO6 SCK | HW-125 SCK | Keep leads short |
| SD SPI3 | GPIO7 CS | HW-125 CS | |
| RTC I2C | GPIO8 SDA | DS3231 SDA | 3.3 V proposed; pull-ups to 3.3 V |
| RTC I2C | GPIO9 SCL | DS3231 SCL | SQW/32K unused |
| W5500 SPI2 | GPIO11 MOSI | W5500 MOSI | Exact breakout and power input HOLD |
| W5500 SPI2 | GPIO13 MISO | W5500 MISO | Exact breakout HOLD |
| W5500 SPI2 | GPIO12 SCLK | W5500 SCK | Exact breakout HOLD |
| W5500 SPI2 | GPIO10 CS | W5500 CS/SCS | Exact breakout HOLD |
| SIM800L UART2 | GPIO14 TX | Through 1 kΩ / 5.6 kΩ divider to modem RXD | Do not direct-wire |
| SIM800L UART2 | GPIO21 RX | Through specified 2N2222A inverter | Do not bypass or change firmware inversion |
| Alarm relay | Not established in reviewed sources | Relay IN | HOLD; do not guess GPIO |

These are retained existing pin assignments, not authorization to change firmware.

## 7. Main HW-519 R4 interface — LS1 explicitly excluded

**Owner decision, 26 November 2026: LS1 will NOT be used in the BIO-EMS Main design.** The four-channel LV/HV MOSFET level-converter module is excluded from the current Main BOM, schematic and wiring plan. The older 20-October peripheral reference that routes GPIO17/18 through LS1 is superseded for this project and must not be used as a build instruction.

The intended interface is direct UART between ESP32 GPIO17/18 and the HW-519 R4 logic-side TXD/RXD terminals, subject to verification of the actual R4 electrical interface:
- ESP32 GPIO17 TX → HW-519 R4 RXD/input (confirm terminal direction against the exact board revision).
- HW-519 R4 TXD/output → ESP32 GPIO18 RX.
- The module logic-side VCC, UART high/low levels and output drive must be confirmed compatible with ESP32 3.3 V GPIO before connection. Do not infer compatibility from the product name or seller listing.
- Do not add LS1 or substitute another level shifter by assumption. If the measured R4 interface is not 3.3 V-safe, stop and obtain a separately approved interface solution before wiring.
- Do not power or connect the ESP32 UART until the R4 supply and logic levels are verified.
- Do not assume bus-side GND is isolated from logic GND or automatically bond it to DC GND. Inspect/measure the topology first.

## 8. MicroSD HW-125

Owner-supplied specification states: 4.5–5.5 V input, onboard 3.3 V LDO and level conversion, terminals GND/VCC/MISO/MOSI/SCK/CS. Intended connection is 5.00 V, DC GND and existing SPI3 mapping GPIO4/5/6/7. Confirm the actual purchased board matches this specification and verify its ESP32-facing logic levels before energising. Physical supply/SPI tests remain OPEN.

## 9. RTC DS3231 V959

Existing mapping: 3.3 V proposed supply, GND, GPIO8 SDA and GPIO9 SCL; SQW and 32K unused. Battery has not been installed. Do not install a CR2032 until the board is fully disconnected, the holder negative/GND relationship and positive-side charging path are inspected, and any potential charging voltage is investigated. A continuity beep alone does not prove the charging topology. RTC retention/timekeeping tests remain OPEN.

## 10. W5500 Ethernet module

Existing firmware pin map: GPIO11 MOSI, GPIO13 MISO, GPIO12 SCLK, GPIO10 CS; INT unused in polling mode; reset handled by module hardware/power-on circuit in the documented interface. However, the exact purchased breakout is not identified. Do not assume its VCC accepts 5 V. Confirm the front/back board markings, regulator, level shifting, reset circuit and pin labels before any power or signal connection. No W5500 connection is approved yet.

## 11. SIM800L supply and UART

- U2 XL4015 is adjusted to 4.00 V for SIM800L only; no-load adjustment does not prove burst capability.
- C1 1000 µF low-ESR electrolytic and C2 100 nF ceramic are intended in parallel directly across modem VCC/GND; observe electrolytic polarity.
- UART TX path uses GPIO14 through 1 kΩ / 5.6 kΩ divider to SIM800L RXD.
- UART RX path uses the specified 2N2222A inverter and three 4.7 kΩ resistors to GPIO21. Confirm manufacturer E/B/C pinout; never infer transistor leg order.
- Keep supply leads short and securely terminated; verify voltage at modem terminals and current during actual GSM transmission.
- Verify actual idle and 9600-baud UART waveforms. No burst or GSM hardware test is recorded PASS.

## 12. Alarm relay and siren

Functional concept recorded on 24 November:
`Protected +24 V → Relay COM → Relay NO → maintained silence switch → Siren positive; Siren negative → 24 V return.`

- Indicator lamps are removed from the design.
- Silence switch is a maintained ON/OFF switch in series with the siren load after relay NO. It silences the siren only; it does not cancel the alarm state or record.
- If switched back ON while the alarm remains active, the siren may sound again.
- Relay module is a 5 V single-channel module shown in owner photos. Exact relay contact rating and 3.3 V GPIO input compatibility are not verified.
- Relay IN GPIO mapping is not established in the reviewed wiring sources. Do not guess it.
- Siren is confirmed as 24 V DC, but nameplate/current/inrush data are not available in the checkpoint.
- Do not choose fuse, conductor size, switch rating or relay contact rating until load and component ratings are known.

## 13. Ground references and protective earth

| Reference | Function | Rule |
|---|---|---|
| DC GND / 0 V | Low-voltage power return | Follow verified non-isolated supply topology |
| HW-519 logic GND | UART-side reference | Verify actual R4 circuit |
| HW-519 bus-side GND | RS485 reference terminal | Do not externally bond to DC GND until topology/continuity is checked |
| PE | Protective earth | Separate safety function; PSU FG/enclosure bonding requires actual markings and qualified review |

No external DC GND-to-PE bond is approved. Do not treat PE, DC GND and RS485 GND as interchangeable.

## 14. Staged verification sequence

1. Identify actual component models/revisions and read all terminal markings.
2. With all power disconnected, map J1–J4 connector numbering and cable continuity; check for shorts.
3. Verify Jx-to-Xx mapping contacts 1–8.
4. Verify each L12/L23/L34 DPST contact truth table.
5. Map R16 COM1/COM2 and T1–T4 with a continuity matrix; verify break-before-make behavior.
6. Confirm CAT6 model/datasheet, conductor gauge, connector rating and voltage-drop calculations.
7. Confirm start/end termination and bias/fail-safe design from actual cable and transceiver specifications.
8. Verify HW-519 R4 direct-UART electrical compatibility and bus/logic ground topology. LS1 is excluded.
9. Measure each converter output unloaded, then under representative load before connecting its load.
10. Resolve W5500 breakout and RTC battery charging path before connecting them.
11. Obtain siren current/inrush and relay/switch datasheets before sizing alarm branch protection.
12. Commission SIM1 only with L12/L23/L34 OFF and selector T1.
13. Record rail voltage at source and load, branch current, signal quality, temperature, instrument identity, date, operator and result.
14. Add further SIM modules progressively only after review of preceding evidence.

## 15. Open HOLD register

| HOLD | Evidence required |
|---|---|
| HW-519 R4 direct-UART interface | Exact board circuit/revision, logic-side supply, UART direction, 3.3 V input/output levels and waveform evidence. LS1 excluded by owner decision; if direct interface is not safe, stop for a separately approved alternative. |
| HW-519 ground topology | Resistance/continuity and circuit review between logic GND and bus-side GND |
| J1–J4 / X1–X4 | Physical numbering and point-to-point continuity record |
| L12/L23/L34 | Exact DPST part and continuity truth table |
| R16 | Exact 2P4T part, COM/throw map and break-before-make proof |
| CAT6 | Exact cable model, characteristic impedance, conductor gauge and power-drop evidence |
| Termination | Cable/transceiver-supported value; 100 Ω provisional only |
| Bias/fail-safe | Actual board inspection and one calculated network if required |
| Branch protection | Measured load, inrush, wire/connector rating and voltage-drop calculation |
| W5500 | Visual identity and header mapping recorded; verify actual regulator/input path, VCC rating, IO levels/level shifting and reset arrangement before connection |
| RTC battery | Positive-side charging-path inspection before CR2032 |
| Alarm | Siren nameplate/current/inrush, relay contact and input rating, silence-switch rating |
| Mains / PE | Qualified electrical review based on actual PSU and enclosure |
| Full hardware acceptance | Staged physical test evidence; CI or documentation cannot substitute |

## 16. Current disposition

**No physical test or acceptance gate is closed by this review.** The wiring schedule is a controlled engineering draft to guide inspection and staged assembly. Keep the existing firmware/software/GPIO/protocol baseline unchanged. Initial SIM-D4 commissioning remains SIM1 only. The Main remains NOT RELEASED FOR ENERGISING until applicable electrical safety checks and design HOLDs are resolved.


## 17. HW-519 R4 — owner-reported isolated continuity measurement (2026-11-26)

The owner confirmed the HW-519 R4 module was completely outside the BIO-EMS circuit and had no external wires or power connected during the test. Using continuity mode, the owner measured between the module's **bus-side GND** terminal (beside A+/B−) and its **logic-side GND** terminal (beside VCC/TXD/RXD) on the same module and heard the continuity buzzer.

**Recorded finding:** continuity exists between the two GND terminals under the reported isolated, unpowered test conditions.

**Wiring disposition and limits:**
- Do not add an external jumper between the HW-519 bus-side GND and logic-side GND terminals; the measured continuity means such a jumper is unnecessary to connect those two module terminals.
- A continuity beep is not a resistance measurement and does not identify the internal circuit path or establish galvanic-isolation performance. The measured resistance value and board-level circuit inspection have not been recorded.
- This result alone does not establish whether or how the module GND reference should connect to the system DC 0 V distribution. Keep the system grounding-topology HOLD open pending resistance measurement/circuit review.
- No external DC GND-to-PE bond is approved.
- The HW-519 logic supply and UART electrical compatibility remain HOLD. No power, UART, RS485 communication, or hardware acceptance test is marked PASS.

This is a measurement observation only. It does not change GPIO, firmware, protocol, or the NOT RELEASED FOR ENERGISING status.
