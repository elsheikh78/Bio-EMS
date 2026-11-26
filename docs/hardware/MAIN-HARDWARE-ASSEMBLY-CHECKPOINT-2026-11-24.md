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
