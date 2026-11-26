# BIO-EMS Main — Hardware Assembly Checkpoint
**Checkpoint:** 2026-11-24  
**Purpose:** Record the component-by-component decisions and the exact next starting points.  
**Status:** Documentation of discussion/design decisions only; no physical test is declared PASS by this record.

## 1. Engineering controls
- The BIO-EMS V1 Engineering Change Freeze remains ACTIVE.
- No firmware, software, GPIO assignment, protocol, or platform changes are authorized by this checkpoint.
- Hardware inspection, wiring, measurements, and documentation may proceed.
- Never treat a proposed wiring decision as physically tested or accepted.
- AC mains work, PE bonding, mains fusing, clearances, enclosure segregation, and strain relief require qualified electrical review. Isolate mains before inspection or wiring.

## 2. Main controller and 5 V rail
### ESP32-S3 DevKitC-1 + Wonjiz 44-pin Expansion Board
- The DevKitC-1 is installed on the Expansion Board.
- Agreed power architecture: regulated 5.00 V from the Main LM2596 to the Expansion Board's designated 5 V input and GND to its designated GND.
- Exact terminal positions have not been physically confirmed because the board is not currently in front of the owner. Confirm silkscreen/pinout before connecting.
- Do not apply 5 V to 3V3 or any GPIO.
- During initial external-supply test, disconnect USB. For USB programming, disconnect external 5 V first to avoid unintended backfeed.
- Physical power test is OPEN.

## 3. Main RS485 — HW-519 R4
- Board identified by owner photos as HW-519 R4.
- Logic-side terminals: VCC, TXD, RXD, GND.
- Bus-side terminals: A+, B−, GND (owner confirmed the third terminal is GND).
- Intended UART direction: ESP32 TX -> module TXD; ESP32 RX <- module RXD; GND reference.
- A+/B− connect to the designed RS485 bus only after the bus wiring/termination checks.
- Proposed logic supply for ESP32 compatibility: 3.3 V, but HOLD for electrical confirmation because the supplied JOY-IT COM-TTL-RS485 manual may not prove the exact HW-519 R4 revision's internal circuit. The manual shows 5 V for Arduino and 3 V for Raspberry Pi (pages 2–3); treat it as supporting reference, not proof of board equivalence.
- Do not assume bus-side GND is isolated from logic GND or automatically bond it to DC GND. Check continuity/topology and the actual transceiver circuit first.
- No power or communication test has been recorded as passed.

## 4. MicroSD — HW-125 adapter
Owner supplied module specifications:
- Supply input: 4.5–5.5 V; use regulated 5.00 V.
- Onboard 3.3 V LDO for the card and level-conversion circuitry are stated in the supplied specifications.
- Pins: GND, VCC, MISO, MOSI, SCK, CS.
- Agreed wiring: VCC -> 5 V; GND -> DC GND; SPI signals -> existing approved ESP32-S3 GPIO assignments. Do not invent or reassign GPIOs.
- Design decision accepted by owner; physical rail and SPI tests remain OPEN. Verify the actual board matches the supplied HW-125 specification before energising.

## 5. RTC — DS3231 V959
- Proposed supply: 3.3 V; GND common; SDA/SCL to the existing approved I2C pins. SQW and 32K currently unused.
- Backup battery has not been purchased or installed.
- Preferred battery candidate: CR2032 3 V non-rechargeable, only after confirming the board has no charging path that would charge a non-rechargeable cell.
- **Next RTC inspection: Sunday 2026-11-29.**
  1. Board fully disconnected from all power and battery absent.
  2. Use continuity mode to check battery-holder negative contact to board GND; record result.
  3. Inspect/trace positive battery contact and any diode/resistor/charging path.
  4. Do not infer charging capability from a continuity beep alone.
  5. Only after circuit review, apply 3.3 V without a battery and measure the battery-holder voltage; investigate any positive charging voltage.
  6. Do not install CR2032 until the charging path is ruled out or appropriately addressed.
- RTC battery retention and timekeeping tests remain OPEN.

## 6. Ethernet — W5500 (photo identification updated 25 November)
- Owner-provided front/back photos and the supplied module reference identify the board as a standard blue W5500 breakout with WIZnet W5500, HR911105A MagJack, 25 MHz crystal, 1117C regulator and 2×5 header.
- Printed header pairs are: SCLK/GND; SCS/INT; MOSI/RST; MISO/GND; 3.3V/5V.
- Provisional signal mapping preserves existing firmware pins: GPIO12→SCLK, GPIO11→MOSI, GPIO13→MISO and GPIO10→SCS; GND→GND. RST and INT remain unused in the current firmware intent.
- The article's 5 V-input / 3.3 V-input and 5 V-tolerant-I/O claims are reference information, not proof of the exact board's regulator path or electrical limits. Do not connect both 3.3 V and 5 V. Supply selection, regulator path, IO compatibility and actual board verification remain HOLD.
- No power or communication test is recorded as passed.

## 7. GSM modem supply
- XL4015 adjusted to 4.00 V; this 4 V rail is for SIM800L only.
- It is not for SIM-D4 modules.
- 1000 uF low-ESR electrolytic and 100 nF ceramic capacitors are connected in parallel across modem VCC and GND, close to the modem; observe electrolytic polarity.
- A no-load 4.00 V adjustment does not prove burst-current capability. Verify supply at modem terminals during GSM transmission; record voltage dip and current using suitable measurement equipment. SIM800L burst capability and stable operation remain untested.

## 8. Alarm circuit
- Siren: owner confirms a 24 V DC siren is available, but its label/current/power data are not currently at hand.
- Indicator lamps: removed from the design.
- Relay: single-channel 5 V relay module shown in owner photos; exact contact rating and control input compatibility with 3.3 V ESP32 GPIO remain to be verified. Do not assume ratings from a different relay pictured in generic material.
- Silence control: maintained manual ON/OFF switch in series with the siren load, downstream of relay NO, so it silences only the siren and does not cancel the alarm state. When re-enabled while alarm remains active, siren can sound again.
- Functional concept: 24 V bus -> protected relay contact (COM/NO) -> silence switch -> siren positive; siren negative -> 24 V return. Final polarity/contact mapping, fuse, wire and switch ratings await the actual siren nameplate/current and relay datasheet.
- Do not assign a fuse value without load current, inrush, conductor and contact ratings.

## 9. Main PSU, PE and DC grounding
- PS1 confirmed by owner: S-72-24, 24 V / 3 A, supplied from 220 V AC.
- 24 V output branches planned for Main LM2596 (5 V), XL4015 (4 V modem rail), SIM-D4 protected 24 V branches, and 24 V siren circuit.
- Fuse architecture: AC input protection and separate protected DC branches are required; exact ratings remain OPEN pending PSU label, load survey, inrush, wire and connector ratings.
- Distinguish PE (protective earth) from DC GND (low-voltage return/reference) and RS485 GND (bus reference). Do not treat them as interchangeable.
- PE connection to the PSU FG/earth terminal and any metal enclosure bonding must follow the actual PSU markings/class and qualified electrical review.
- No external DC GND-to-PE bond has been approved.
- Do not automatically tie the HW-519 bus-side GND to DC GND until isolation/topology is checked.

## 10. Next work sequence
1. W5500 visual identification is recorded above; resolve its power path and logic compatibility by electrical inspection before connection.
2. Continue component-by-component Main wiring review without changing frozen GPIO/firmware.
3. 2026-11-29: resume DS3231 battery-holder and charging-path inspection.
4. Obtain siren nameplate/current data when available; then calculate alarm branch fuse, switch and wiring ratings.
5. Obtain PSU terminal/nameplate photos and perform qualified PE/mains review before any exposed AC work.
6. Complete measured load survey before final fuse sizing.
7. Test Main branches individually, then integrate. Start SIM-D4 commissioning with SIM1 only per existing folded-RS485 build draft.

## 11. Acceptance status
All items above are design decisions, owner confirmations, or pending checks as explicitly stated. No hardware test, electrical safety inspection, power qualification, GSM burst test, RS485 signal-integrity test, or system acceptance is marked PASS by this checkpoint.


## 12. Engineering decision addendum — DC fuse planning and SFM-27-I siren (2026-11-26)

**Status:** Preliminary design guidance only — NOT RELEASED FOR ENERGISING. This addendum records the discussion and does not close the fuse-sizing or electrical qualification HOLDs.

### 12.1 Owner-confirmed siren identification

- Owner supplied photographs identify the installed siren/buzzer marking as **SFM-27 型-I**, described on its label as **Electronic Buzzer / Continuous Sound**.
- The visible label states **DC 3–24 V**. The intended BIO-EMS supply is 24 V DC, which is within the printed voltage range.
- The visible label does **not** state rated current, power, inrush current, or a fuse recommendation.
- Do not treat the label voltage range as proof of current consumption or continuous operation at 24 V without the manufacturer's full datasheet.

### 12.2 Preliminary buzzer branch estimate

- A **30 mA planning estimate** was discussed as a conservative provisional current allowance for the buzzer, not as a measured value or a confirmed manufacturer rating.
- A **100 mA DC branch fuse** was proposed provisionally for the buzzer positive feed, upstream of relay COM, subject to confirmation of the actual buzzer current, fuse time-current characteristic, holder DC voltage rating, conductor ampacity, and relay/silence-switch ratings.
- Proposed functional path remains: protected +24 V → buzzer branch fuse F7 → relay COM → relay NO → maintained Silence switch → buzzer positive; buzzer negative → 24 V return.
- This proposal does not authorize energising the buzzer circuit. If the actual buzzer current or startup behavior is incompatible with a 100 mA fuse, revise the fuse only after checking wire and contact protection requirements.

### 12.3 Preliminary 24 V branch fuse planning table

The following values were discussed as **initial planning candidates only**, not approved final fuse selections:

| Branch | Preliminary candidate | Qualification |
|---|---:|---|
| PS1 24 V output main protection | 3 A DC maximum candidate | Verify PSU protection behavior, fuse coordination, wire/terminal ratings and startup behavior; do not assume this fuse regulates the load to 3 A |
| U1 Main LM2596 input branch | 1 A DC | Preliminary only; confirm actual 5 V load and converter input current |
| U2 XL4015 / SIM800L input branch | 1 A DC | Preliminary only; GSM burst behavior and converter input current not measured |
| SIM-D4 J1 | 0.5 A DC | Preliminary only; confirm each module load, local converter input current, cable and connector capacity |
| SIM-D4 J2 | 0.5 A DC | Same qualification as J1 |
| SIM-D4 J3 | 0.5 A DC | Same qualification as J1 |
| SIM-D4 J4 | 0.5 A DC | Same qualification as J1 |
| Siren branch F7 | 100 mA DC | Provisional, based on 30 mA planning allowance; actual buzzer current not confirmed |

**Important system-level constraint:** PS1 is owner-confirmed as S-72-24, 24 V / 3 A. The sum of branch fuse ratings may exceed 3 A and does not represent actual load current; each branch fuse protects its branch conductors/components. The simultaneous operating load must remain within the PSU's 3 A rating with suitable margin. The preliminary upper-end estimates discussed for U1 (0.2–0.4 A at 24 V), U2 (0.4–0.6 A at 24 V), and each SIM-D4 branch (0.1–0.2 A at 24 V) can approach or exceed the 3 A source budget when all four SIM-D4 units operate together, before adding the buzzer and any unaccounted loads. Therefore **PS1 capacity for the fully populated four-SIM configuration is NOT YET CONFIRMED**.

The current ranges above are rough engineering planning estimates only. They are not BOM specifications, supplier guarantees, or measured consumption. In particular, include the 5 V relay module and all Main 5 V loads in the U1 load budget; avoid double-counting the SIM800L, which is on the separate U2 rail.

### 12.4 Rules for final fuse selection

1. Place branch fuses in the positive conductor as close as practical to the source/distribution point.
2. Select each fuse to protect the smallest-rated downstream conductor, connector, PCB trace and component in that branch, while tolerating legitimate operating/inrush current.
3. Confirm fuse DC voltage rating and interrupting capacity are suitable for the 24 V DC source and available fault current.
4. Confirm fuse-holder and terminal ratings; do not select a fuse based only on the nominal load current.
5. The main 3 A protection candidate does not replace branch protection and does not guarantee the PSU will never be overloaded.
6. Reconcile the four-SIM simultaneous load budget against the 3 A PSU rating before declaring the full configuration acceptable.
7. No fuse value is released for energising until the applicable load, conductor, connector, relay and switch ratings are supported by component datasheets or justified engineering evidence.

### 12.5 Next evidence needed

- Full datasheet or supplier specification for the exact SFM-27 型-I buzzer, especially current at 24 V.
- Relay module exact model and DC contact rating; Silence switch DC rating.
- Actual LM2596 and XL4015 module specifications and expected load envelopes.
- SIM-D4 module and local LM2596 input-current specifications.
- Wire gauge, connector and terminal current ratings for every branch.
- A reconciled worst-case 24 V load budget for Main + SIM-D4 × 4 + siren, compared with PS1 3 A rating.

**Disposition:** Record the above as preliminary engineering guidance only. Existing GPIO/firmware/protocol assignments remain frozen. No hardware acceptance or release-to-energise status changes.


## 13. Engineering design addendum — Main enclosure ventilation fan (2026-11-26)

**Status:** Owner-confirmed design intent; component not yet purchased or installed. This is a planned design feature, not a physical implementation or test result.

### 13.1 Fan presence and airflow concept

- Owner confirms that a **24 V DC ventilation fan is to be included in the BIO-EMS Main enclosure design**.
- The selected airflow arrangement is **exhaust**: the fan is intended to extract air from inside the enclosure and discharge it outside.
- Accordingly, the enclosure design must include dedicated air-inlet ventilation openings to allow replacement air to enter.
- The preliminary arrangement discussed is filtered lower/side air intake and upper exhaust, positioned to encourage airflow across the internal equipment rather than a short-circuit path directly from inlet to fan.
- An intake dust filter is part of the preliminary concept; access for inspection and cleaning should be considered.

### 13.2 Items deliberately left open

- Fan make/model, dimensions, airflow rating, noise, bearing type and rated current: NOT SELECTED.
- Fan mounting position and exact airflow path: preliminary only; confirm against the actual enclosure layout and component heat sources.
- Vent opening dimensions, grille/free area and filter specification: NOT DEFINED.
- Fan branch fuse, wire gauge, terminal/connector ratings and power-budget impact: HOLD until the selected fan datasheet and actual branch design are available.
- Enclosure IP/dust protection after adding inlet and exhaust openings: requires review; do not assume the original enclosure rating is retained.
- Condensation/moisture exposure and environmental suitability: assess for the installation location.

**Disposition:** Include a 24 V DC exhaust fan and corresponding inlet ventilation provision in the Main enclosure design baseline. Do not mark the fan as purchased, installed, wired, tested or accepted. No firmware, GPIO, protocol or control-behavior change is implied or authorized by this addition. Existing Engineering Change Freeze remains ACTIVE.


## 14. HW-519 R4 — measured GND continuity observation (2026-11-26)

**Status:** Owner-reported continuity observation; resistance value and circuit-level inspection not yet recorded.

- Owner confirmed that HW-519 R4 was completely disconnected from the BIO-EMS circuit and all external wiring during the measurement.
- With the meter in continuity mode, the owner measured between the **bus-side GND terminal** (beside A+/B−) and the **logic-side GND terminal** (beside VCC/TXD/RXD) on the same HW-519 R4 module and obtained a continuity beep.
- This establishes continuity between those two GND terminals under the reported unpowered, isolated test conditions. It does not by itself quantify the resistance, identify the exact internal path, or prove galvanic/non-isolation performance under operating conditions.
- Wiring disposition: do not add an external jumper between the module's bus-side GND and logic-side GND terminals; the observed continuity makes such a jumper unnecessary for joining those two module terminals.
- This observation does not authorize a separate external bond to PE, nor does it by itself decide how the module's GND reference is connected to the system DC 0 V rail. Preserve the existing HOLD on full grounding topology pending resistance measurement and circuit review.
- HW-519 supply voltage, UART logic compatibility, RS485 bus wiring, and power/communication tests remain OPEN. No release-to-energise status changes.
