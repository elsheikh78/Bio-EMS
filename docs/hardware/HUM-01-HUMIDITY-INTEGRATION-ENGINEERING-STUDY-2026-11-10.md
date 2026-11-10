# HUM-01 — BIO-EMS Humidity Integration Engineering Study

**Date:** 10 November 2026  
**Status:** ENGINEERING STUDY / PROCUREMENT AND FIELD VALIDATION HOLD  
**Scope:** Cold rooms and dry stores  
**Decision:** Preserve the existing DS18B20 SIM-D4 temperature acquisition path. Prefer an independent industrial temperature/RH transmitter using RS485 Modbus RTU for field deployment. DHT22 is bench-only / low-risk evaluation candidate, not the default field sensor.

## 1. Executive decision

BIO-EMS requires relative-humidity telemetry in both cold rooms and dry stores. The current SIM-D4 operating firmware is a four-channel DS18B20 acquisition device. Its four independent 1-Wire inputs, 4.7 kΩ pull-ups, Nano ATmega328P and Modbus RTU register map are temperature-specific. DHT22/AM2302 uses a different proprietary single-wire protocol and is not electrically or protocol-compatible with DS18B20 1-Wire.

Do not connect DHT22 to an existing DS18B20 channel or silently reinterpret a SIM-D4 temperature channel as humidity.

**Preferred field architecture:** one or more independent industrial T/RH transmitters, each with RS485 Modbus RTU, connected as addressed nodes on the Site Controller's RS485 bus. The selected transmitter must have a documented RH accuracy, temperature accuracy, operating range, condensation/environmental rating, probe construction, Modbus register map, supply range, isolation/protection details and calibration evidence. A product listing saying “IP65” or “industrial” is not sufficient by itself.

**Cost-optimized development alternative:** a separate BIO-EMS SIM-H prototype using a local microcontroller and SHT31/SHT35 sensor head. Keep the digital sensor interface short and local to the MCU; use RS485 for the long field run. This is a custom BIO-EMS instrument and requires enclosure, filter/membrane, condensation, EMC, cable and calibration qualification. It is not equivalent to buying an industrial transmitter.

## 2. Verified current repository baseline

- SIM-D4 Nano firmware: ATmega328P; four independent DS18B20 inputs on D2–D5; one 4.7 kΩ pull-up per input to 5 V; external three-wire probes.
- RS485: HW-519 automatic-direction TTL/RS485 interface in the current bench arrangement; 9600 baud, 8N1, Modbus RTU FC03.
- Module addressing: 1–4; four temperature channels per module.
- SIM-D4 holding registers: 0 firmware ID; 1 profile; 2 address; 3 channel count; 4–7 signed temperature tenths °C; 8–11 status; 12 sample age seconds.
- ESP32-S3 Site Controller currently requests 12 registers (0–11) and decodes a temperature-only profile. Do not change that decoder in the humidity study branch.
- Backend defines SensorType.HUMIDITY. This confirms a domain enum exists; it does not prove end-to-end humidity acquisition, validation, alarms, reports or commissioning support.
- Universal Platform Foundation describes one physical sensor exposing multiple telemetry types (for example, temperature plus relative humidity). This is the appropriate long-term data model.

The existing hardware register states that no production/pilot hardware revision is released. Any humidity device remains a new engineering candidate until its own controlled design and FAT are approved.

## 3. Options comparison

| Criterion | DHT22 added to SIM-D4 | Separate BIO-EMS SIM-H (SHT31/35) | Industrial RS485 Modbus T/RH transmitter |
|---|---|---|---|
| Reuse of current SIM-D4 | Poor; changes channel semantics and protocol | Good; SIM-D4 untouched | Excellent; SIM-D4 untouched |
| Long cable suitability | Poor without a local controller; proprietary single-wire timing | Good only if MCU is local to probe; RS485 carries the long run | Good when the transmitter is designed/rated for the intended cable and bus |
| Measurement quality | Entry-level; AM2302 typical RH accuracy ±2% at 25 °C, maximum error varies with RH | SHT31 typical ±2%RH; SHT35 typical ±1.5%RH under datasheet conditions | Product-specific; require datasheet and calibration evidence |
| Condensation suitability | Not specified for condensing use; accuracy specification explicitly excludes condensation | Sensor element alone is not a condensation-proof probe; head/filter design and recovery tests required | Potentially best, but only if manufacturer documents condensation/condensation recovery and probe construction |
| RS485 integration | Requires a local MCU and firmware bridge | Native BIO-EMS Modbus node after development | Native Modbus, subject to register-map driver |
| Maintenance | Low-cost sensor replacement, but weak field robustness | BIO-EMS owns calibration, enclosure and repair | Replaceable calibrated transmitter/probe; vendor dependence |
| Development effort | Medium/high due to mixed channel firmware and compatibility | Medium/high: new node firmware, sensor head, Modbus profile and qualification | Low/medium if register map is standard and complete |
| Field recommendation | No | Prototype / cost-down option | Preferred |

### Option A — mixed SIM-D4 channels

Not recommended. It would require each channel to carry a sensor-type configuration and different acquisition routines. Existing register interpretation, status semantics, sampling, conversion timing and tester assumptions would all need versioned changes. A failed humidity sensor must not be decoded as a failed temperature probe. This increases regression risk for the already-established temperature path.

### Option B — independent SIM-H

Viable as a controlled cost-reduction project. The sensor must be located close to the MCU, with I²C kept short. RS485, not I²C or DHT one-wire, should be used for the long field cable. A vented probe head with a replaceable hydrophobic filter may be evaluated, but filter response delay and contamination must be measured. SHT31/SHT35 are sensor ICs/modules, not automatically complete industrial probes.

### Option C — industrial Modbus T/RH transmitter

Preferred for first field deployment. It minimizes BIO-EMS-specific analog/digital sensor acquisition code and keeps the field device on the established RS485/Modbus transport. Before purchase, obtain the exact model datasheet and confirm: supply (preferably compatible with the actual field rail), slave address configuration, baud/parity, register addresses and scaling, signed temperature format, RH units, invalid-value encoding, update interval, response time, accuracy over the actual temperature range, condensation rating, IP rating, cable length, galvanic isolation/surge protection and calibration certificate availability.

## 4. Intended system topology

```text
DS18B20 probes ── SIM-D4 (addresses 1–4) ──┐
                                           ├── shared RS485 bus ── Site Controller
Industrial T/RH Modbus node(s) ────────────┘                         │
                                                                     └── normalized telemetry
```

The bus design must be revised before connection: verify node count, unique slave addresses, topology, termination at physical ends, bias/fail-safe, reference/common-mode limits, isolation, surge protection, cable shield/earthing and power voltage drop. The current folded four-SIM interconnect is an engineering draft and is not automatically approved for additional nodes. The T/RH node must not be attached until bus loading and electrical compatibility are checked.

## 5. Telemetry and data contract

A physical T/RH instrument should be represented as one Sensor with two normalized telemetry streams:

- `TEMPERATURE` — canonical unit °C.
- `HUMIDITY` — canonical unit %RH.

Each sample must carry sensor identity, telemetry type, value, engineering unit, source timestamp, received timestamp, quality/status, and driver/profile identity. Preserve raw register values and raw device status where practical. Do not silently convert missing, CRC-failed, stale, out-of-range or sensor-fault values to zero.

Recommended quality states include VALID, STALE, COMMUNICATION_ERROR, SENSOR_FAULT, OUT_OF_RANGE and CONFIGURATION_ERROR. The exact enum names must follow the existing backend conventions after a code-path audit.

Temperature and humidity from one physical instrument may have different alarm thresholds and reporting rules. They must not be merged into one scalar or treated as two physical devices unless the domain model requires separate logical Sensors.

## 6. Required firmware and platform changes

### Site Controller firmware

- Add a separately versioned Modbus driver/profile for the selected transmitter; do not change SIM-D4 profile 1.
- Read the vendor's documented registers and validate function code, byte/word order, scale, sentinel values, CRC and response length.
- Add configurable slave address and serial parameters only where supported by the hardware.
- Add per-node timeout, stale detection, reconnect behavior and bus mutex use consistent with current RS485 scheduling.
- Publish both temperature and RH samples with independent quality states.
- Do not block existing SIM-D4 temperature polling when a humidity node is missing.
- Add unit tests with captured/constructed Modbus frames, invalid CRC, exception frames, short responses, sentinel values and out-of-range values.

### SIM-H prototype firmware (only if Option B is pursued)

- New firmware profile and independent image; no change to SIM-D4 firmware.
- SHT31/SHT35 driver with CRC/checksum validation and explicit sensor status.
- Keep I²C trace short and physically protected; the long run is RS485.
- Define Modbus register map and protocol version before implementation.
- Provide unique address selection and safe power-up defaults.
- Add watchdog, sensor disconnect detection, stale age and controlled sampling interval.
- Do not label the prototype as an approved industrial probe before environmental qualification.

### Backend / platform

- Audit existing HUMIDITY handling from ingestion through persistence, API, realtime updates, alarms, notifications, dashboard, reports, exports and audit trail.
- Ensure units and precision are canonical (%RH) and do not assume all Sensors are temperature-only.
- Support a single physical sensor producing two telemetry types, following UPF-01.
- Add humidity-specific alarm thresholds, hysteresis/deadband, delay, acknowledgement and escalation configuration without reusing temperature defaults.
- Include humidity in historical trends, alarm history, device health and audit/operations reporting.
- Add configuration metadata for driver, model, Modbus address, register map version, calibration date/due date and probe location.
- Add localization strings in Arabic and English.
- Update UAT and commissioning workflows; ensure viewer role remains read-only.

### Hardware Tester

- Add a distinct humidity-node qualification profile; do not reinterpret the four-channel SIM-D4 temperature test.
- Record device model/serial, firmware/driver version, calibration reference, test points, ambient conditions, cable length, bus settings and raw readings.
- Export humidity-specific results to JSON/CSV/PDF while preserving existing qualification evidence and history.
- Test missing sensor, invalid CRC/register, Modbus timeout, bus recovery, power cycle and long-duration stability.

## 7. Preliminary Egypt cost model (EGP)

Prices below are observed online listings on 10 November 2026 where available; they are budgetary only, not supplier quotations or approved procurement prices.

| Candidate | Observed price | What the price covers | Limitation |
|---|---:|---|---|
| DHT22/AM2302 module | 150–210 EGP; some listings higher | Hobby sensor/module only | Not industrial probe; no RS485; no condensation approval |
| SHT31 module | about 150 EGP listing | Bare/board-level I²C module | Not a field probe; one listing was out of stock |
| SHT31 cable/weatherproof assembly | about 845 EGP | Listed 1 m cable assembly | I²C, 1 m only; weatherproof does not prove cold-room condensation suitability |
| SHT31 weatherproof assembly, alternate seller | about 1,750 EGP | Enclosed I²C probe listing | Listed out of stock; vendor claims require verification |
| Industrial RS485 Modbus T/RH transmitter | Quote required | Complete industrial device/probe | No sufficiently verified local price found; do not invent one |

For an initial engineering budget, carry:
- DHT22 bench experiment: 150–300 EGP per sensor, plus cable, connector and protective mounting.
- SHT31 SIM-H prototype: 150–845 EGP sensor element/assembly depending on module versus cabled probe, plus MCU, RS485 interface, power conversion, enclosure, terminals, protection and assembly. A realistic complete prototype budget must be quoted from the selected BOM; the sensor price alone is not the node price.
- Industrial RS485 transmitter: request at least three written quotations for the exact model/specification. Compare landed price, warranty, calibration certificate, replacement probe availability and delivery. Do not approve a cheaper device whose condensation/environmental specification is absent.

Indicative online sources:
- Aosong AM2302 official technical manual: https://www.aosong.com/uploadfiles/2025/04/20250417105409216.pdf
- DHT22 Egyptian listing comparison: https://electronicsegypt.com/ar/p/dht22-am2302-temperature-and-humidity-sensor-module
- RAM SHT31 module listing (availability must be rechecked): https://www.ram-e-shop.com/ar/shop/kit-sht31-sht31-temperature-humidity-sensor-module-9216
- SHT31 cable assembly listing: https://makerselectronics.com/ar/product/sht31-outdoor-temperature-humidity/
- Sensirion SHT3x datasheet: https://sensirion.com/media/documents/213E6A3B/63A5A569/Datasheet_SHT3x_DIS.pdf

## 8. Qualification plan — mandatory before field release

Test in both cold-room and dry-store representative conditions. Do not assume that a device qualified in a dry store is qualified for a cold room.

1. Compare against a traceable reference hygrometer and thermometer at representative points, including the actual cold-room temperature range and humidity range.
2. Include RH points around 40%, 60%, 80%, 90% and the highest expected site condition; include temperature points around 0 °C, 5 °C and 10 °C where relevant.
3. Record as-found and as-left error, repeatability, channel/node variation, response time and uncertainty.
4. Run a minimum 72-hour stability test with continuous logging.
5. Test sensor disconnect, bus disconnect, CRC/register errors, power cycling, controller restart and recovery without corrupting temperature acquisition.
6. Test the intended maximum cable route and actual RS485 topology with all planned nodes online.
7. Perform a controlled condensation/recovery test only under a documented safe procedure. Record wetting, recovery time, drift and permanent damage. Do not expose unprotected electronics to water.
8. Verify calibration interval and certificate traceability with Quality.
9. Confirm alarm thresholds, hysteresis, delay, notifications, audit events, dashboard and reports through UAT.

Provisional engineering targets for screening only (not a regulatory or customer acceptance claim): RH error no worse than ±3 %RH over the agreed operating range after calibration, temperature error no worse than ±0.5 °C where temperature from the humidity probe is used, no unexplained dropouts during the 72-hour run, and documented recovery after the environmental test. Final limits must be approved by BIO EGYPT Quality and based on the actual storage specification and reference uncertainty.

## 9. Procurement gates and implementation sequence

1. Freeze the actual RH operating range and acceptable uncertainty for each monitored-area class (cold room versus dry store).
2. Obtain three industrial Modbus transmitter datasheets/quotations and one sample of the leading candidate.
3. Review register map, power, bus isolation, condensation, probe/filter design and calibration certificate.
4. Bench-test one sample on an isolated RS485 setup, then on the populated BIO-EMS bus.
5. Implement the driver behind a separate hardware profile and feature flag.
6. Complete backend end-to-end HUMIDITY audit and tests.
7. Complete Hardware Tester profile and UAT.
8. Approve hardware revision, BOM, wiring drawing, firmware version, calibration process and FAT evidence before pilot procurement.

## 10. Explicit decisions and non-decisions

**Decided by this study:** scope includes cold rooms and dry stores; existing SIM-D4/DS18B20 path remains unchanged; industrial RS485 Modbus T/RH transmitter is the preferred field architecture; DHT22 is not the field default.

**Not yet approved:** exact manufacturer/model, sensor quantity per room, placement, Modbus register map, cable length, bus topology changes, final price, calibration interval, alarm thresholds, production hardware revision and deployment.

**Implementation boundary:** this document records the engineering study only. No operating firmware, backend behavior, production BOM or released hardware is changed by this commit.
