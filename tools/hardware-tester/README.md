# BIO-EMS Hardware Tester 0.9.0

Standalone Windows bench evidence for the ESP32-S3 Direct-16 controller. It does
not commission the platform, send automatic test messages, replace calibration,
or approve field deployment. The cellular modem remains a separate measured test.

## Operating Direct acquisition

1. Connect only the isolated bench controller to USB-UART; keep external power
   disconnected. In **6 Operating firmware**, choose **Main ESP32-S3 pilot.15**,
   check the selected COM, and flash/verify only when an update is required.
   **Read Main status (no flash)** is a read-only identity check after reboot.
2. Power off before wiring. For the first probe use **B1 / GPIO1**, 3.3 V,
   common ground, and a single 4.7 kΩ pull-up between data and 3.3 V.
   Probe data GPIOs B1–B8 are 1, 2, 15, 16, 39, 40, 41, 42.
3. In **1 Test setup**, select **Main Direct / n DS18B20** using the number
   actually wired (1–16), enter unit/operator and limits, then start a hardware
   run. Record the distinct ROM and bus for each probe. A mapped missing probe
   retains its channel; a hardware reset or transport retry is retained as a fault.
4. Review **2 Live sensors** and the lower log. Defaults require 20 valid samples
   per channel and at least 60 seconds. Finalize and export PDF, JSON and CSV
   under **4 Records / PDF**. Manual checks remain required for PASS.
5. For staged acceptance choose **7 Qualification guide** (HQT-6). Manual
   evidence includes actual cable topology, storage/RTC, network and SIM800L.

## Separate isolated GPIO4 QC

**5 Flash QC firmware** replaces the operating image with an ESP32-S3-only QC
sketch. Disconnect SD and all external peripherals, use only one probe on GPIO4,
and choose **ESP32 / 1 sensor**. Restore the operating image using tab 6 before
returning to Direct. Never move a Direct probe to GPIO4 as a Direct test.

## Package and records

Windows artifacts include the operating image, isolated QC image and the pinned
USB flash helper. A build manifest validates the source revision, file hashes
and allowed flash offsets. Normal operating flashing does not intentionally erase
NVS. An invalid prior binding requires an explicit operator cutover; the Tester
does not clear it. Sealed records remain unchanged; retired runs can be exported
as historical evidence, not scored as current Direct qualification.

Run the host regression suite with `python -m unittest discover -s tests -v`.
See [Operating firmware](OPERATING_FIRMWARE_GUIDE.md) and the Arabic operator guide.
