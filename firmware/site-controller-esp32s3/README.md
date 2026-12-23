# BIO-EMS ESP32-S3 Direct-16 Site Controller

## Direct-16 acquisition — pilot.15 candidate

This firmware requires the `direct-ds18b20` device profile, up to 16 individually
mapped DS18B20s on eight independent 1-Wire data buses. SIM800L is the independent cellular modem
and remains available. W5500 (GPIO10–13), microSD (GPIO4–7), RTC I²C
(GPIO8/9), and SIM800L UART (GPIO14/21) retain their existing electrical contracts;
an enabled peripheral or configurable mains/battery input conflicting with the
Direct GPIOs prevents Direct initialization.

| Direct bus | B1 | B2 | B3 | B4 | B5 | B6 | B7 | B8 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| ESP32-S3 data GPIO | 1 | 2 | 15 | 16 | 39 | 40 | 41 | 42 |

These are candidate pins for the documented ESP32-S3 DevKitC-1, not validation of
an unknown clone or existing extension-board wiring. B5–B8 require the external
GPIO JTAG group unused. Use an isolated bench assembly first.
Each populated bus starts with one 4.7 kΩ pull-up to regulated 3.3 V; never pull an
ESP32-S3 pin to 5 V. Probes use externally powered three-wire wiring, with data
and ground routed as a pair. Begin with one probe per cable/bus for Manial and qualify
the actual cable runs. Do not fan long point-to-point cables out as a passive
star from a single bus. A resistance value and GPIO assignment do not establish
an allowed cable length; qualify rises, CRC, sensor faults, noise, and recovery.

The controlled installation profile maps `channel` 1–16 to `sensorBus` 1–8 and
a 16-digit uppercase family-28 `sensorRom` (CRC last). Use the same binding,
health, HTTPS telemetry, alarm and SD replay protocols; missing or invalid
probes never shift downstream channels or emit guessed data. For a new Direct
site use a fresh logical-device configuration, record the ROM for each location,
and pair through the usual governed workflow. Existing queued records are not
converted when changing profile; back them up or resolve them before reassignment.
A board with an existing binding but no usable Direct map reports `INVALID_DIRECT_BINDING` and does not send telemetry, replay data, or start automatic SMS. Data are retained. Back up and explicitly revoke/clear the old binding and commission Direct before enabling monitoring. Existing valid Direct bindings are preserved by a normal operating firmware flash.

`directscan` is a read-only USB command for an unbound bench board or bound Direct
device. It reports bus numbering/GPIO, bus status, ROM, status and temperature
for discovered probes; configured probes also report channel, and mapped missing
probes retain their slots. Status 0 is OK, 1 is missing, 2 is CRC/data error and 3
is a bus fault (including unsupported parasite powering). A truncated inventory is
not acceptance. A successful diagnostic establishes neither site commissioning nor
continuous monitoring. Verify 2, 4 and 8 probes at Manial, then qualify 16 before
claiming release capacity; check traces and a full cold start, disconnect/reconnect,
temperature/reference comparison, W5500/SD/RTC coexistence and SIM800L activity.

## Operating and qualification boundaries

Use Hardware Tester 0.9.0 tab 6 for the pilot.15 operating image, and select the actual Direct probe count in Test setup. Tab 5 is an independent one-probe QC image that uses GPIO4, with SD disconnected. The staged qualification checklist is HQT-6; code checks, a working USB scan, and a linked acquisition report do not replace physical qualification.

The firmware sends live and replay readings through the authenticated device runtime. HTTPS endpoint-name checking remains mandatory with a controlled device trust root. Native MQTT endpoint fields are pairing metadata, not proof of native MQTT publishing.

## Identity model

One firmware build is used across the Pilot fleet:

- firmware version: `0.1.0-pilot.15`;
- MQTT protocol version: `1.3`;
- binding schema version: `1`.

The firmware version is **not** the device identity. Each physical controller derives a
hardware UID from the ESP32-S3 station MAC and receives a unique
`platform_binding_id` after one-time pairing.

The binding is:

`logical installation UUID -> device_id -> hardware_uid -> platform_binding_id`

This binding survives normal BIO-EMS Windows Repair/Upgrade because the logical installation
UUID is persisted with the customer data. Replacing the customer PC is handled by the
platform installation transfer/restore workflow, not by copying a controller identity.

## Pilot pairing flow

The normal Pilot workflow is now orchestrated by BIO-EMS:

1. Create and validate the logical installation in System Owner -> Installation configuration.
2. Queue the validated revision for Device Provisioning.
3. Open System Owner -> Device provisioning and connect the ESP32-S3 by USB.
4. Detect the controlled COM port and supported ESP32-S3.
5. Select the already-defined logical Device.
6. Select automatic Ethernet → Wi-Fi → Bluetooth for runtime fallback, enter fallback Wi-Fi credentials and the LAN-reachable BIO-EMS HTTPS origin. Individual Wi-Fi/Ethernet modes remain available. Initial binding requires an IP path; BLE requires the local Windows USB BLE adapter and bundled relay after binding.
7. Press **Flash & Bind Device**.
8. BIO-EMS flashes the governed common firmware, issues the short-lived pairing credential
   server-side, sends the bootstrap commands over the local serial connection, verifies the
   returned hardware UID and `platform_binding_id`, and records audit evidence.
9. The 12-digit pairing credential is not displayed to the operator and is never persisted on
   the controller.
10. When all logical Devices in the revision are bound, BIO-EMS materializes the runtime
    Device/Sensor inventory and transitions the installation to `CONFIG_ACTIVE`.

The serial commands `status`, `setwifi`, `setplatform`, `pair` and `clearbinding`
remain available for controlled engineering diagnostics only; they are not the normal
commissioning UX.

Current Pilot CLI parsing requires a Wi-Fi SSID without whitespace. This constraint is validated
before provisioning so an unsupported SSID cannot be silently misconfigured.

## Build

Use Espressif ESP-IDF 5.5.5. The governed build enables `CONFIG_APP_REPRODUCIBLE_BUILD=y`; `package_firmware.py` fails closed if the generated `sdkconfig.h` does not confirm this setting. Every package manifest records `reproducibleBuild: true`. Independent firmware workflows must produce byte-identical bootloader, partition-table and application images from the same source commit. Hardware Tester embeds the original Main manifest and rejects any mismatch between its bundled images and that manifest.

Use Espressif ESP-IDF 5.5.5:

```text
cd firmware/site-controller-esp32s3
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

## Security boundary for this Pilot foundation

The backend code hashes the short-lived pairing code, rate-limits public claim attempts,
rejects replay, prevents one active hardware UID from binding to multiple devices, verifies the
approved firmware/protocol version, and creates an immutable platform binding identity.

Once a Device has an ACTIVE platform binding, telemetry/heartbeat messages must carry the same
platform binding ID and hardware UID. Unpaired boards remain available for controlled bench checks during the Pilot
transition; after pairing, omission or mismatch is rejected.

The Windows installer generates a customer-local HTTPS certificate. During USB provisioning,
the provisioner transfers its public certificate to the ESP32, which verifies the HTTPS peer
against that certificate for pairing and telemetry. Main requires endpoint-name validation; the configured DNS name or IP must match the server certificate SAN. Use the governed certificate/trust maintenance workflow for mismatches. USB provisioning also sets and stores the PC's UTC time so certificate
validation works after controller reboot. This bench clock can drift; the production design
needs trusted time synchronization or an RTC. The governed firmware manifest records the
exact source commit.

The current customer-local HTTPS certificate model is not yet the final BIO-EMS Root CA /
Device CA / mTLS architecture. Before Production:

- validate the BIO-EMS server certificate against the controlled BIO-EMS CA;
- generate a per-device private key on the controller/secure element;
- issue a unique client certificate;
- require MQTT mTLS and topic authorization;
- enable Secure Boot, Flash Encryption and signed firmware after recovery procedures pass;
- add revocation/replacement and clone-detection tests.

Do not burn irreversible security eFuses on development boards during this Pilot stage.
## Network selection and retained W5500 bench wiring

Current automatic commissioning configures Ethernet first, Wi-Fi second and encrypted BLE third. The backend accepts a delivery only through an authenticated application acknowledgement. Wi-Fi credentials must be provided for fallback; BLE terminates at the bound local Windows host and does not replace IP-based initial pairing. Upgrade the client before Main and retain binding identity during policy changes.

Use [the resilience guide](../../docs/current/MAIN-RESILIENCE-AND-FEATURE-SETTINGS.md) for 15-second failed-IP cooldown, 10-second higher-path stability, 60-second candidate policy rollback, SD retention and critical health behavior. These timers are not measured zero-gap sampling or instantaneous failover guarantees.

The following **new bench pin assignment** is configurable through `menuconfig`;
verify the actual ESP32-S3 board and W5500 module before connecting it. These pins
are not a statement that the earlier Word wiring diagram already used this map.

| W5500 | ESP32-S3 default |
|---|---|
| MOSI | GPIO11 |
| MISO | GPIO13 |
| SCLK | GPIO12 |
| CS | GPIO10 |
| INT | Unconnected; polling mode |
| RST | Module hardware reset/power-on reset; no MCU reset GPIO |

specified power input and 3.3 V logic; do not connect a 5 V logic signal to ESP32-S3.
W5500 driver initialization and link recovery require bench verification on hardware.

## SD offline replay (pilot.6)

The Main can persist failed timestamped deliveries to a FAT microSD card on a separate
SPI3 bus (MOSI4/MISO5/SCLK6/CS7, configurable). Never format an existing card on mount
failure. Fresh USB or authenticated platform time is required after cold boot before
historical buffering; an old NVS epoch alone is not sufficient. Up to eight queued
samples replay per cycle with original timestamps and REPLAY mode; acknowledgement
is required before deletion. Missing/full/corrupt media are explicit serial faults.

See [behavior, limits and deployment](../../docs/current/SD-OFFLINE-REPLAY.md) and
[central battery, four-SIM topology and wiring](../../docs/hardware/MAIN-CENTRAL-BATTERY-AND-SD-2026-10-18.md).
This is source implementation, not physical qualification or a guaranteed backup duration.

## pilot.9 RTC and GSM bench wiring
See [the dated hardware reference](../../docs/hardware/MAIN-SIM-WIRING-REFERENCE-2026-10-20.md) for exact terminal schedules and commissioning holds. DS3231 uses SDA8/SCL9 at 3.3V. SIM800L UART2 uses TX14 through the specified 1k/5.6k divider, RX21 through the specified NPN inverter; RX inversion defaults on. Do not substitute direct wiring. Modem VCC is a separate 4V burst-capable supply. `rtc` inspects commissioning/UTC, `gsmdiag` checks registration, and `gsmtest +<international-number>` sends one real bench SMS. There is no autonomous alarm/fallback SMS policy in this revision. No physical hardware tests have been performed by the build.

Central backup topology, supervision inputs, SD limits and physical acceptance: [battery and SD design](../../docs/hardware/MAIN-CENTRAL-BATTERY-AND-SD-2026-10-18.md). New Main health incidents are local-only; cloud Viewer export and autonomous GSM alarm fallback are not implemented.
