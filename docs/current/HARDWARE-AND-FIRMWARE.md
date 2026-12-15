# Hardware, Firmware and Standalone Tester

The 0.22.0 Direct-only engineering candidate targets ESP32-S3 Main pilot.15
and Hardware Tester 0.9.0. Review [project state](../../PROJECT_STATE.md)
before treating a source candidate as a released or accepted build.

## Operating hardware

- Up to sixteen three-wire DS18B20 probes on eight 1-Wire buses. Bind each
  channel to the actual probe's bus and factory ROM. There is no auxiliary
  sensor controller in the operating build.
- Retained subsystems: W5500, Wi-Fi, microSD, DS3231 RTC, and SIM800L SMS.
  The cellular modem is independent of the retired sensor acquisition path.
- Use the [Direct-16 signal map](DIRECT-16-DS18B20.md). Power off before
  rewiring. Verify board/module identity, supply rails and level translation.
  On an isolated test board use one approved power source; do not parallel
  USB and external supply. Do not energize the installed assembly on this
  document alone.

## Windows bench workflow

1. Extract the complete matching Tester package and close any other serial
   programs. Connect the isolated ESP32-S3 over its USB-UART port.
2. In **6 Operating firmware**, choose the matching ESP32-S3 image. Use
   **Read Main status (no flash)** if this version may already be present.
   Routine operating firmware upload is not a full erase or commissioning.
3. In **1 Test setup**, select **Main Direct / 1 DS18B20** for a probe
   on B1/GPIO1. Run with at least 20 valid readings for one ROM, at least
   60 seconds and no transport faults. Use **2 Live sensors** for the log.
4. Finalize and export JSON, CSV or PDF under **4 Records / PDF**. Retain
   failed and repeated runs. A retry remains an error even if readings resume;
   simulator/demo runs cannot be accepted as physical evidence.
5. Separately qualify shared-B1 probe identification, four and eight probes,
   installed cables and all sixteen before claiming the full capacity.
   Manual checks and independent network, storage, RTC and alarm tests
   still apply. See [qualification](QUALIFICATION-AND-ACCEPTANCE.md).

**Isolated QC is not the operating test.** Tab 5 writes the ESP32-S3
QC sketch using GPIO4. Disconnect the operational SD harness and other
peripherals before using that GPIO. Restore operating firmware for B1/GPIO1.

## Existing installations

Do not silently change an old installation's identity, wipe history, or put
Direct-only firmware onto a commissioned non-Direct unit. Back up the
configuration and evidence before considering a controlled cutover.
For a separately approved bench cutover, retain the original SD offline
and unmodified, power down before removing it, and start without it.
An explicitly cleared board preserves pending health history in a verified
archive before clearing local binding; bad or unarchivable history blocks
the operation. Back up the old installation before its platform binding is
revoked. Use a clean reviewed card for the new mapping and do not force an
erase to skip any guard. Prior reports are not Direct acceptance evidence.

## Release boundaries

Match the firmware and installer manifests to the exact CI source commit.
Signed Windows installer and repair checks do not establish behavior on
a customer's hardware. Flashing images, approving new electrical wiring
and qualifying the site are separate steps. The A/B maintenance build is
designated-board only; do not use it as the ordinary bench image.
