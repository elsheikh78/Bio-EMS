BIO-EMS ESP32-S3 SD DIAGNOSTIC (bench use only) | 2026-12-23
Temporary independent read-only SD protocol firmware. Not the BIO-EMS operating
firmware; monitoring and sensor/RTC functions are intentionally not running.

Wiring stays as pilot.15: MOSI GPIO4, MISO GPIO5, SCK GPIO6, CS GPIO7.
Keep SD adapter powered from its verified regulated supply and share its GND with
ESP32. Do not connect external +5V to the ESP32 5Vin while powered via USB.
Ensure the module's SPI signals are safe at 3.3V before connecting.
Use the test FAT32 card. No formatting or write commands are performed.

1. Extract this entire ZIP to a new writable folder on Windows. Close Hardware
   Tester and any serial monitor. Use the UART port that previously FLASHED
   successfully (likely COM6; verify the actual COM number).
2. Double click Flash-SD-Diagnostic.cmd. It checks chip and partition layout,
   then saves and verifies the original factory APP partition in RECOVERY.
   It will only write the diagnostic application after you type FLASH.
   Do not remove USB or power while flashing/verification is in progress.
   Stop and share the exact error if it stops. Do not erase flash.
3. Keep the card and both supplies connected. Double click
   Capture-SD-Diagnostic.cmd. Select the COM used to READ serial successfully
   (e.g. COM4 on native USB; UART COM6 may also work). If you change USB sockets,
   close the first capture before reconnecting, then select the new port.
   The tool records for 35 seconds; press RST once if there is no output.
   Send SD-DIAG-RESULT-*.txt. We need at least one complete BEGIN/END report.
4. After we review the results, use Restore-Operating-Firmware.cmd from the
   SAME extracted folder, select the working UART flash port, type RESTORE.
   It checks board MAC, partition-table hash and the backup hash, writes only
   the original app, and verifies it. Do not delete RECOVERY.
   Reopen Hardware Tester and validate sensors and RTC again.

The only flash region modified is the verified factory partition at 0x10000.
No bootloader, partition table, NVS or RTC changes; no SD data reads/writes or
filesystem mount. Backup/restore has been exercised with a simulated flasher;
real Windows + physical ESP32 testing remains to be done.
Firmware prints low-speed raw CMD0/CMD8 responses and stock ESP-IDF SPI3 card
initialization result (default maximum, then 400 kHz maximum). Success in standalone probe does NOT
prove filesystem, sustained writes, or BIO-EMS offline replay acceptance.

Source included. Built using ESP-IDF v5.5.5. The bundled Windows esptool v5.1.0
is from https://github.com/espressif/esptool/releases/tag/v5.1.0 (see license).

Build verification: ESP-IDF v5.5.5 (b774170ff46c393eeb5e495ea37936038d3f4f4f);
231536-byte application, valid esptool image checksum and validation hash;
fits the 0x177000 factory app partition. UART0 115200 and USB Serial/JTAG.
Actual SD wiring/hardware not available for verification.
Official Windows esptool release ZIP SHA256:
f68a8f7728adfc59cd60f9424928199e76eac66372c7bdc23898aa32753a437a
