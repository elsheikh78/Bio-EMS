BIO-EMS pilot.15-sdbench.1 | 23 Dec 2026 | BENCH CANDIDATE ONLY

Evidence: first tested card returned valid raw CMD0/CMD8 but failed CSD CRC
(0x109), at both driver speed settings. Second card: 7 complete cycles, stock
20 MHz maximum failed SCR with 0x107 and 400 kHz maximum after the raw
preconditioning sequence succeeded every time (7744512 x 512-byte sectors).
This is card initialization, not FAT mount or write/replay qualification;
speed and preconditioning were not independently isolated.

Operating candidate based on delivered commit
0776eb2ba3b9a4f4c8c5f6147b63ce9937996c5e (pilot.15).
Only SD storage source and APP descriptor version changed. The existing
pilot.15 wire protocol and Tester compatibility remain unchanged; boot log
identifies SD_BENCH_PATCH=pilot.15-sdbench.1. No change to GPIO assignments,
RTC, DS18B20, Ethernet, Wi-Fi or SIM800L. No formatting on mount failure.
Use the second, known-initializable test card; do not change the wiring.
SD is capped at 400 kHz, with two bounded preconditioning/mount attempts
and startup stabilization. Do not use in production before acceptance.

1. Extract this ZIP into the SAME previous SD diagnostic folder containing
   esptool.exe, Capture-SD-Diagnostic.cmd and RECOVERY/backup.json.
2. Close Hardware Tester. Double click Install-SD-Operating-Bench.cmd.
   Enter the COM port already used successfully for flashing (e.g. COM4).
   The script requires the original verified recovery backup, checks the
   board MAC and partition-table hash, then asks you to type FLASH.
   No erase-all, NVS, bootloader or partition table writes are performed.
3. After flash verification, run Capture-SD-Diagnostic.cmd on the working
   reading COM. When ready press RST once; send the saved result text.
4. Check Hardware Tester: Assembly / manual evidence -> Start hardware run
   -> Inspection / evidence -> Capture Main USB diagnostics. Expected
   SD mounted=1, timeTrusted=1, RTC commissioned=1; validate sensor readings.
   An unbound board can have queued=0. We have not yet qualified file writes,
   offline data replay, or operation with the other components.
5. If recovery is needed, run Restore-Operating-Firmware.cmd from the original
   folder. It checks the verified original backup before restoring the APP.
   Never delete RECOVERY or erase flash.

The source patch is included for traceability. This is a local bench candidate,
not a merged official release; promote only after physical bench validation.

Verification: ESP-IDF v5.5.5 cross-build PASS, application 1,375,936 bytes
in 0x177000 partition, valid checksum and validation hash.
Host regression checks: UART framing, historical binding isolation, Direct
DS18B20 channel mapping, offline queue, RTC/GSM protocol, TLS policy PASS.
SD stub checks: frequency, bounded retries, no format, cleanup, queue open
PASS. Installer simulated against actual app image; wrong-board guard PASS.
The real new APP has not been flashed/tested on the user's board yet.
