# Direct-16 DS18B20 engineering candidate

Direct-16 uses one ESP32-S3 DevKitC-1, up to eight 1-Wire data lines, and up
to sixteen three-wire DS18B20 probes in total, selectable per installation.
El Manial is the first eight-probe installation, not a product setting. There is no
RS485 module, Nano/SIM-D4, or SIM-D4 addressing in a new Direct installation.
Existing legacy installations retain their saved acquisition mode; they are
not silently converted. SIM800L is the separate cellular modem, not SIM-D4.

**Status:** engineering/bench candidate. This is not permission to energize
an installed assembly or a statement of field acceptance. Verify the exact
board, probe wire functions, rail/backfeed behavior, cable paths and worst-case
lengths before final wiring. Keep the previous commissioned configuration
and build available until a tested migration is approved.

## Candidate wiring

| Direct bus | ESP32-S3 GPIO | Example with eight separate home runs |
| --- | ---: | --- |
| B1 | 1 | Probe 1 |
| B2 | 2 | Probe 2 |
| B3 | 15 | Probe 3 |
| B4 | 16 | Probe 4 |
| B5 | 39 | Probe 5 |
| B6 | 40 | Probe 6 |
| B7 | 41 | Probe 7 |
| B8 | 42 | Probe 8 |

GPIO39–42 are reserved for the probe buses in Direct mode; do not use external
pin JTAG simultaneously. Do not use GPIO4 from the older isolated QC sketch
with the operating SD harness. Retained signal assignments: W5500 MOSI 11,
MISO 13, CLK 12, CS 10; microSD MOSI 4, MISO 5, CLK 6, CS 7; DS3231 SDA 8,
SCL 9; SIM800L GPIO14 TX and GPIO21 RX through the documented interface.
Those are signal assignments, not breakout-module power approvals. Preserve
the verified power supplies and level translation for the exact peripherals.

For a short-cable bench line: probe VDD to regulated 3.3 V, GND to the same
reference, DQ to its line, and one initial 4.7 kΩ pull-up per data line (DQ to
3.3 V). No parasite power and no pull-up to 5 V at an ESP32 pin. For shared
lines, qualify the actual cable and topology; do not join long home runs
into a passive star simply to reach sixteen sensors. Do not install a
resistor per probe on an already pulled-up shared line.

## Identification and acceptance

Devices can be provisioned for the direct profile without virtual SIM-D4
modules. Record a physical label, bus and factory ROM for every probe. A
logical channel belongs to the configured bus and ROM; discovery order
alone is never an operational assignment. A disconnected or CRC-invalid
probe must not substitute another probe's reading or carry forward old data
as fresh. A change to an existing operational sensor mapping requires a
controlled commissioning action.

1. On the bench, qualify two short probes first. Test the Hardware Tester
   **Main Direct / 2 DS18B20** profile over Main USB-UART. A read-only
   Direct scan does not require platform credentials.
2. Repeat with four and then eight, recording an intentional disconnect /
   recovery and ensuring unaffected channels keep their identity. Qualify
   Manial using the longest installed cable and intended power arrangement.
3. Bench-test all sixteen simultaneously before advertising sixteen
   installed channels as a qualified capacity. Verify cold boot, supply
   stability, missing/CRC reporting and endurance at the full population.
4. Verify actual values and fault/recovery on the customer platform and
   viewer. Independently test W5500/Wi-Fi failover, microSD queue/replay
   without duplicate readings, RTC retention and SIM800L SMS with an
   authorized test recipient. Record results before field acceptance.

Primary wiring references: [DS18B20 data sheet](https://www.analog.com/en/products/ds18b20.html),
[Analog Devices 1-Wire long-line design guide](https://www.analog.com/en/resources/technical-articles/guidelines-for-reliable-long-line-1wire-networks.html),
and [Espressif ESP32-S3-DevKitC-1 pinout](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html).
