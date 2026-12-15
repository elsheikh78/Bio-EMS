# Direct-16 operating firmware

- Use only **Main ESP32-S3 pilot.15** from **6 Operating firmware** in the
  matching release ZIP. Keep the complete folder together. The manifest verifies
  source commit, original ESP32-S3 build manifest, tool and image checksums and
  permitted offsets. The programmer does not erase configuration.
- For an isolated bench controller use one USB-UART cable and no external
  supply. Enter assembly/operator and select the correct COM in **1 Test setup**.
  **Detect operating target** may reset, but does not write. **Flash operating
  firmware and verify** writes the verified package and checks booted firmware.
  Both are distinct from sensor qualification. Do not flash a live controller
  without a planned maintenance/cutover and a recoverable backup.
- Leave an existing valid Direct binding intact. A board that reports
  `INVALID_DIRECT_BINDING` retains its data and does not send readings; back up
  and revoke/clear/recommission it under System Owner control if needed, not as
  an automatic part of firmware installation.
- Direct B1 is GPIO1. The isolated QC image uses GPIO4 and is installed from
  **5 Flash QC firmware**, with the SD module disconnected.
- After boot select the actual number of probes (1–16) in **1 Test setup**,
  run acquisition, and verify each distinct ROM. Finalize and export the run.
  A recovered retry is still a recorded transport fault.
- SIM800L still serves separate SMS alerting. Verify actual physical modem,
  network, RTC and SD operation under the staged qualification checklist.
