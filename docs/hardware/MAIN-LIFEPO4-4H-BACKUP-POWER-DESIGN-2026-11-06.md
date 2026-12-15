# BIO-EMS — Central LiFePO4 Backup Power Design

> **Direct-only supersedes this acquisition design.** Keep the historic evidence and qualified component restrictions. Old module loads, harnesses and proposed current/fuse/backup values are not approval for a Direct assembly; verify the new BOM and loads separately. Use the [current Direct-16 guide](../current/DIRECT-16-DS18B20.md).
**Document:** MAIN + four SIM-D4 central backup supply, charging, protection and acceptance  
**Revision:** 0.1  
**Date:** 2026-11-06  
**Status:** Engineering design draft — component selection and physical qualification OPEN  
**Scope:** One MAIN, up to four SIM-D4 units, sixteen DS18B20 probes; 240-minute backup target

> **Safety and status:** This document is a low-voltage functional design specification, not an approved mains wiring drawing and not evidence of a tested battery system. Do not energise or purchase unverified modules solely from generic listings. A qualified electrician must implement and inspect the AC side, earthing, fusing, enclosure segregation and clearances. Final fuse ratings, wire gauges and operating thresholds must be checked against the selected battery, BMS, converters, connectors, cable lengths and actual measured load.

## 1. Design decision

The selected design target is a **25.6 V nominal, 20 Ah LiFePO4 battery (8S)** for the complete BIO-EMS system: MAIN plus four SIM-D4 modules, with a required backup duration of 240 minutes.

| Parameter | Design target |
|---|---:|
| Chemistry | LiFePO4 |
| Cell configuration | 8S |
| Nominal battery voltage | 25.6 V |
| Charge regulation voltage | 29.2 V CC/CV, subject to battery maker limits |
| Capacity | 20 Ah |
| Nominal stored energy | 512 Wh |
| BMS | 8S LiFePO4, 20 A continuous discharge class preferred |
| Charger | Dedicated 29.2 V LiFePO4 CC/CV, 4 A nominal |
| Backup converter | Regulated 24.0 V buck-boost, at least 5 A continuous / 120 W class |
| System DC bus | 24 V nominal |
| Required autonomy | 4 hours |
| Design status | Draft; no component model approved and no hardware acceptance claimed |

A 15 Ah pack is not selected: it reduces end-of-life and load-growth margin. A 20 Ah pack is the recommended procurement target, provided its cells and BMS are genuine and its continuous/peak ratings are documented.

## 2. Load and autonomy sizing

The earlier 1.0–1.5 A at 24 V figure is a provisional planning estimate, not a measured maximum. It must not be treated as the final fuse or supply rating.

For preliminary battery sizing, use a conservative planning envelope of **60 W continuous system load** until a calibrated DC power measurement is recorded with:
- MAIN ESP32-S3, RTC and microSD operating;
- GSM modem transmitting at its worst expected burst duty;
- all four SIM-D4 Nano/HW-519 modules active;
- all sixteen DS18B20 probes connected;
- all DC/DC converters operating at representative load.

Battery energy check:
- Nominal energy = 25.6 V × 20 Ah = 512 Wh.
- Planning usable-energy factors: 80% maximum routine depth of discharge × 90% converter efficiency × 80% retained capacity at the chosen ageing/design point.
- Planning usable energy = 512 × 0.80 × 0.90 × 0.80 = **295 Wh**.
- At 60 W, estimated design-point autonomy = 295 / 60 = **4.9 hours**.
- At 36 W, estimated design-point autonomy = 295 / 36 = **8.2 hours**.

These are sizing estimates, not a runtime guarantee. Actual autonomy depends on battery cell quality, temperature, BMS cutoff, converter efficiency, modem duty cycle, load, ageing and voltage-drop losses. The four-hour acceptance test must be run on the assembled complete system.

### Mandatory load survey

Before final release, measure and record:
1. 24 V bus current at idle, normal polling, all four SIMs active and GSM transmission.
2. Battery-path input current at minimum permitted battery voltage under the same load.
3. 24 V bus minimum/maximum during source transfer and GSM bursts.
4. Battery charge current and temperature during recharge.
5. Converter, connector, fuse-holder and cable temperature after thermal stabilisation.

Use a calibrated DC power analyser or shunt-based meter with adequate bandwidth for modem bursts. A handheld multimeter alone may miss short current peaks.

## 3. Functional power architecture

Use two independent power paths into a controlled 24 V bus. Do not connect the battery directly to the S-72-24 output.

```
                    220 VAC (qualified AC compartment)
                         |
              +----------+-----------+
              |                      |
          AC protection          AC protection
              |                      |
          S-72-24 PSU          29.2 V / 4 A
           24 V / 3 A         LiFePO4 charger
              |                      |
       PSU path protection       8S LiFePO4
              |                 25.6 V / 20 Ah
       reverse-blocking                |
       ideal-diode path              8S BMS
              |                       |
              |                 Battery fuse
              |                       |
              |              24 V buck-boost
              |                5 A / 120 W
              |                       |
              |                reverse-blocking
              |                ideal-diode path
              |                       |
              +------ DC power-path / ORing -----+
                                                  |
                                            24 V MAIN BUS
                                                  |
                                     +------------+-----------+
                                     |            |           |
                                  MAIN loads   SIM1..SIM4   future loads
```

The drawing is a functional architecture, not a point-to-point mains schematic. The power-path stage must:
- accept the S-72-24 path and the battery-converter path;
- prevent reverse current from either source into the other;
- provide automatic source transfer without a Main reset;
- have a continuous current rating of at least 5 A at 24 V, with documented transient capability;
- tolerate the actual input voltage range and load inrush;
- provide a defined preferred-source behavior.

### Preferred-source coordination

The preferred implementation is a documented dual-input 24 V DC UPS/power-mux controller or two correctly rated reverse-blocking ideal-diode stages with controlled source priority. Do not simply parallel two ordinary buck/boost outputs.

If a voltage-priority ORing arrangement is used, set and verify the PSU and battery-converter output hierarchy within the limits of all 24 V loads. The exact setpoints must be chosen only after reviewing the S-72-24 adjustment range, Main/SIM input limits, ORing forward drop and transfer behavior. Do not assume that two nominally 24.0 V supplies will share current predictably.

The battery converter remains enabled/ready while mains is present if the selected power-path requires seamless takeover. Verify standby losses and thermal behavior. If the chosen module uses a relay or delayed transfer, measure bus dip and prove no ESP32/Nano reset occurs.

## 4. Charger design

Use a dedicated AC-input LiFePO4 charger with:
- chemistry explicitly specified as 8S LiFePO4;
- regulated output 29.2 V CC/CV, only if permitted by the battery manufacturer;
- nominal charge current 4 A (0.2 C for 20 Ah);
- charge termination and restart behavior appropriate to LiFePO4;
- no lead-acid equalisation, desulfation or float algorithm;
- temperature protection and preferably an inhibit input controlled by BMS;
- isolation and safety approvals appropriate to the installation.

**Do not use the S-72-24 24 V output as a direct charger.** Do not connect a generic 29.2 V charger to the 24 V system bus. The charger output connects only to the battery/BMS charge port or common BMS port exactly as specified by the selected BMS and battery maker.

A 4 A charger is a target, not an unconditional requirement. Confirm that the battery maker allows at least 4 A charge current and that the BMS charge path supports it. If the BMS has separate P− and C− terminals, follow its exact wiring diagram; never assume common-port topology.

## 5. Battery pack and BMS specification

Procurement specification:
- assembled 8S LiFePO4 battery, 25.6 V nominal, 20 Ah;
- documented cell manufacturer/model and traceable capacity test;
- 8S BMS designed for LiFePO4 chemistry;
- 20 A continuous discharge rating preferred, with documented peak rating and duration;
- charge-current rating at least the selected charger current;
- cell overvoltage and undervoltage protection;
- charge/discharge overcurrent and short-circuit protection;
- cell balancing;
- battery and MOSFET temperature monitoring;
- low-temperature charge inhibit (commonly around 0 °C, but use the cell manufacturer's exact limit);
- high-temperature charge/discharge protection;
- accessible status/alarm output or telemetry if available.

A BMS current rating is not a battery capacity rating. Verify the actual cell discharge rating, interconnects, BMS MOSFET thermal design and enclosure. Do not parallel two 12 V batteries with unrelated internal BMS units as a substitute for a purpose-built 8S pack.

## 6. DC protection and conductor design

Provisional low-voltage protection architecture:
- Battery positive: DC-rated fuse close to the battery positive terminal, before the converter.
- Battery negative: route through the BMS exactly as its manufacturer specifies; do not bypass its current measurement or protection path.
- 24 V bus: dedicated main DC fuse and separate protected branches for MAIN and SIM1–SIM4.
- Charger output: protection sized to charger output, battery and BMS instructions.
- Converter: input/output overcurrent and thermal protection; do not rely only on an undocumented module's onboard protection.
- All battery conductors insulated, mechanically restrained and protected against abrasion; cover exposed terminals.

Preliminary component classes (not final fuse approvals):

| Location | Preliminary class | Finalisation condition |
|---|---|---|
| Battery-to-converter fuse | 7.5 A DC-rated candidate | Recalculate from maximum converter input current at minimum battery voltage, inrush, cable ampacity and converter fault current |
| 24 V bus fuse | 5 A DC-rated candidate | Confirm actual maximum load and S-72-24 current capability |
| Converter output | 24 V / 5 A continuous minimum | Confirm thermal derating and transient rating |
| Battery wiring | 1.5 mm² copper minimum candidate for short protected battery leads | Recalculate by length, installation method, temperature, fault clearing and local standards |
| 24 V distribution | 1.5–2.5 mm² copper candidate | Recalculate by branch current, CAT6 run length, voltage drop and connector ratings |

Fuse interrupt rating and DC voltage rating must be suitable for the battery's prospective short-circuit current. A fuse marked only for AC is not automatically suitable for a DC battery circuit. Place the battery fuse as close as practicable to the positive terminal. The final fuse value must protect the smallest downstream conductor and connector, not merely match the BMS rating.

## 7. Low-voltage supervision and firmware interface

The hardware design should expose isolated or appropriately conditioned signals to Main:
- MAINS_PRESENT (or PSU_OK);
- BATTERY_LOW / BMS_ALARM;
- optional charger status;
- optional battery voltage/current/temperature telemetry via a supported monitor.

Do not connect raw battery voltage or 24 V signals directly to ESP32 GPIO. Use a suitably rated isolated output, optocoupler or documented divider/conditioning circuit with input protection and a verified common-reference strategy. Reserve GPIOs only after checking the current Main pin map and firmware. Do not assume an unused GPIO exists.

Firmware must distinguish:
- mains absent;
- battery supplying load;
- battery low warning;
- BMS cutoff/fault;
- charger active/fault;
- unknown/unwired input.

A low-battery threshold must be based on the selected pack maker's discharge curve and the actual loaded voltage, not a generic LiFePO4 voltage table. BMS cutoff is a last-resort protection, not the normal software alarm threshold.

## 8. Physical wiring sequence

1. Keep AC disconnected and battery isolated.
2. Verify the battery label, 8S chemistry, BMS model, polarity and manufacturer's wiring diagram.
3. Verify the charger output polarity and 29.2 V setpoint with no battery connected, only if its manufacturer permits no-load adjustment.
4. Wire charger to the BMS charge terminals exactly per its diagram; keep the charger AC input isolated.
5. Wire battery positive through the correctly calculated DC fuse to the converter input positive.
6. Wire battery negative through the BMS discharge path to converter input negative, following common/separate-port BMS topology.
7. Set the buck-boost output to the approved 24 V bus setpoint before connecting it to Main.
8. Verify reverse blocking and source priority on a current-limited bench supply before connecting the S-72-24.
9. Wire each source to the power-path stage; verify polarity, isolation/reverse current and output setpoint.
10. Connect the 24 V bus to Main and protected SIM branches only after unloaded and dummy-load checks.
11. Add mains wiring only through qualified personnel, with enclosure segregation and protective earth.
12. Perform staged transfer and autonomy tests below.

Never connect/disconnect battery leads under load unless the selected equipment explicitly permits it. Do not adjust converter potentiometers while connected to sensitive electronics.

## 9. Acceptance test plan

Record raw measurements, equipment IDs, calibration status, battery serial/lot, BMS and converter model/revision, firmware version, operator and date.

| Test | Method | Acceptance evidence |
|---|---|---|
| Battery identity | Inspect datasheet/label/cell traceability | Confirm 8S LiFePO4, 25.6 V, 20 Ah |
| BMS protections | Review exact datasheet and controlled protection test | OV/UV/OC/SC/temp/balance behavior documented |
| Charger | Measure CC/CV profile and charge current | Within battery/BMS maker limits; no lead-acid modes |
| PSU path | Run complete load from S-72-24 | 24 V bus within every connected device's approved range |
| Battery path | Run complete load from battery converter | Stable regulated bus, no thermal or current limit |
| Reverse-current test | Isolate each source in turn and measure | No unsafe backfeed into inactive source |
| Transfer | Remove AC under full load and restore | No MCU reset, sensor loss or data corruption; record bus minimum and transfer time |
| GSM burst | Trigger repeated modem transmissions during transfer | No bus collapse, reboot or communication fault |
| Full-population load | Main + four SIM-D4 + sixteen probes | Record stable polling and maximum current/power |
| Autonomy | Full load on battery for 240 minutes | No BMS cutoff, no reset, no unexplained missing samples; retain continuous logs |
| Recharge | Restore AC after autonomy test | Recharge profile/current/temperature within specifications |
| Thermal | Stabilise at maximum expected ambient/load | Battery, BMS, charger, converter, fuse and terminals within manufacturer limits |

The autonomy acceptance run must start from a fully charged, balanced battery and use the actual complete installed system. Record load profile and ambient temperature. A successful four-hour run at a reduced load does not qualify the full system.

## 10. Procurement checklist

Request written datasheets and actual model numbers before payment:
1. 25.6 V 20 Ah LiFePO4 8S battery, traceable cells, integrated 8S BMS, 20 A continuous class.
2. 29.2 V 4 A isolated LiFePO4 CC/CV charger explicitly for 8S LiFePO4.
3. 24 V regulated buck-boost converter, 5 A continuous minimum / 120 W class, with thermal derating and reverse-current information.
4. Dual-input 24 V DC power-path/UPS controller, 5 A continuous minimum, documented seamless transfer and reverse blocking; or an engineered ideal-diode implementation.
5. DC-rated battery fuse and holder, bus fuse and branch fuses, selected after conductor/fault analysis.
6. Suitable copper cable, ferrules, covered terminals, strain relief and enclosure mounting hardware.
7. Optional isolated mains-present and BMS alarm interfaces; optional battery monitor/shunt.

Reject listings that omit continuous rating, temperature derating, chemistry, charge profile, BMS port diagram, cell identity or safety documentation.

## 11. Open design holds

- [HOLD-1] Actual complete-system power/current measurement is not yet recorded.
- [HOLD-2] Battery manufacturer, cell model and BMS exact model are not selected.
- [HOLD-3] Charger exact model and its isolation/charge profile are not selected.
- [HOLD-4] Buck-boost and power-path/ideal-diode exact models are not selected.
- [HOLD-5] Final fuse values, DC interrupt ratings, wire gauges and connector ratings require calculation against selected hardware.
- [HOLD-6] Main GPIO/supervision input allocation and firmware integration require review.
- [HOLD-7] AC compartment, PE bonding, mains fuse and clearances require qualified electrical review.
- [HOLD-8] Transfer, GSM burst and 240-minute full-population autonomy tests are not yet performed.

**Release boundary:** This document approves a procurement/design target only. It does not authorise energising the battery circuit or claim HW acceptance. Close each HOLD with model-specific evidence and measured results before release.

## 12. Revision history

| Revision | Date | Change | Status |
|---|---|---|---|
| 0.1 | 2026-11-06 | Initial central 8S LiFePO4 4-hour backup architecture, charger, BMS, power-path, protection and test specification | Engineering draft; physical qualification open |
