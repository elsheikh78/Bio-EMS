# Direct-16 bench evidence: sensors, DS3231 and microSD — 20–23 December 2026

**Disposition:** partial bench evidence reviewed; **not a production release,
not field/SITE-01 acceptance**. The controlling gate/status record is
[PROJECT_STATE.md](../../../../PROJECT_STATE.md). The board was unbound in
PAIRING_MODE; the controller had not been commissioned to a live platform.
Record board/probe/card identifiers and raw owner evidence in the controlled
private bench record; this public record omits MAC, probe ROMs, serial numbers,
computer screenshots, credentials and customer-specific identifiers.

**ملخص:** نجح Direct 1 وDirect 4 حسب إفادة المشغّل، ونجح اختبار الاحتفاظ بوقت
الساعة، ثم نجحت تهيئة كارت SD الثاني مع نسخة التشغيل المعدلة. اختبار التسجيل
والاستعادة على المنصة لم يتم بعد. الخطوة التالية W5500، ثم Wi-Fi/failover،
ثم SIM800L، وأخيرًا اختبار التكامل والتسجيل والاستعادة.

## 1. Configuration and evidence boundaries

- Main: ESP32-S3 DevKitC-1 class, 44-pin extension; reported chip revision v0.2.
  Test build uses a 4 MB flash layout on a physical 16 MB device. That boot
  warning is not the SD error. Never repartition/erase the board as a diagnostic.
- Baseline: BIO-EMS Direct-only 0.22.0 engineering candidate, Hardware Tester
  0.9.0 / HQT-6, Main 0.1.0-pilot.15; PR
  [#334](https://github.com/elsheikh78/Bio-EMS/pull/334) head
  `2a56af3dfde0dafa83d8f47ccf933096729823af`, delivered merge snapshot
  `0776eb2ba3b9a4f4c8c5f6147b63ce9937996c5e`, ESP-IDF v5.5.5.
  PR remains open/draft as checked 23 December; this is not a tagged release.
- Bench wiring and nominal test assignments (not approval of an unknown
  breakout board or installed harness):

| Module | GPIO / power |
|---|---|
| DS18B20 Direct 4 | B1 GPIO1 (two distinct ROMs), B2 GPIO2, B3 GPIO15, each remaining line one probe; 3.3 V and common GND; one 4.7 kΩ pull-up per populated data line |
| DS3231 V959 | SDA GPIO8, SCL GPIO9, 3.3 V, GND; SQW and 32K unconnected; CR2032 only if no charging circuit |
| microSD HW-125 | MOSI GPIO4, MISO GPIO5, SCK GPIO6, CS GPIO7 (SPI3 separate from W5500 SPI2); adapter VCC from regulated separate 5 V supply; common GND; verify 3.3 V-safe SPI signaling |

All tests use short bench wiring. When USB supplies the ESP32, do **not**
bridge external +5 V to its 5Vin input. Never use resistance/continuity mode
with power applied. Do not infer supply/current/transient or electrical
qualification from continuity or DC voltage alone.

## 2. 20 December — Direct sensors (operator-reported)

- Direct 1 and Direct 4 passed according to the bench operator. Four-probe
  topology deliberately includes two probes sharing GPIO1; firmware
  distinguishes them by factory ROM. Three lines use three pull-ups, not
  four. The applicable acceptance procedure is
  [Direct-16 wiring](../../../current/DIRECT-16-DS18B20.md).
- Example bench limits discussed: -10 to 50 °C, maximum spread 2 °C, at least
  60 seconds / 20 valid readings per channel, zero invalid readings, maximum
  gap 20 seconds. Reference tolerance only applies with a traceable reference
  measurement; no calibration or field accuracy claim here.
- The 23 December operating diagnostic screenshot independently confirms four
  discovered responding probes with status=0 after the SD patch. The original
  Direct 1/4 time-series and formal passed counters have not been attached as
  signed acceptance evidence; 8/16 probes, long leads, missing-probe
  recovery, endurance and calibration remain open (HW-11/12).

## 3. 22 December — DS3231 RTC

Initial diagnostics: readable=0, commissioned=0 and timeTrusted=0 despite
3.3 V at VCC/GND. The guarded Windows RTC setup tool set UTC on the
unbound pilot.15 bench controller via USB rather than wiping or reflashing it.
Then a working clock reported readable=1, commissioned=1, timeTrusted=1.

- The operator reported a CR2032 cell and no charging circuit (this last
  circuit condition is operator-reported, not independent electrical approval).
- Before/after values at approximately 11:10:49 and 11:22:33 Cairo showed
  advancing time after a USB power-removal interval, with all three status flags
  still 1. Those are observation times, not a claim that the entire interval
  was unpowered. Dec 23 boot subsequently logged UTC restored from commissioned
  DS3231 (battery/OSF valid).
- Limited bench RTC powered reading and backup-retention check succeeded.
  Check installed-power retention, reference/time accuracy, OSF faults and
  trusted UTC during the full offline replay test.

## 4. 22–23 December — SD failure investigation

| Step | Observed/reported result | Interpretation |
|---|---|---|
| Power | USB-fed extension's labelled 5Vin did not provide usable 5 V output; 3.3 V rail present. External regulated supply measured 5.2 V at HW-125 VCC/GND with card fitted. | Use separate supply; avoid backfeeding ESP USB. |
| Ground and wiring | SPI wire continuity reported; initially no ground continuity between separate supplies. Common ground added. HW-125 regulator tab measured 3.3 V with SPI disconnected. Static detached MISO was 0 V. | Common reference required; regulator DC measurement and detached MISO do not establish dynamic signal quality or prove module fault. |
| Media | More than one card tried; 4 GB and FAT32 reported; formatting and swapping alone did not solve pilot.15 mount failure. | No further format/erase justified. |
| Read-only boot capture | `sdmmc_init_sd_if_cond: send_if_cond (1) returned 0x108`; `sdmmc_card_init failed (0x108)`; STORAGE_UNAVAILABLE. | Invalid response in early CMD8 initialization, prior to filesystem or user-sector writes; not evidence of write protection. |
| Independent SD diagnostic, card A | Six complete cycles, raw CMD0=01, CMD8=01 00 00 01 AA at half periods 20 and 5 µs. Stock driver and 400 kHz maximum both failed later at CSD data CRC 0x109 (got bb96, expected a2c6). | Physical communications exist; failing stage is not FAT. Card A not accepted. |
| Same diagnostic, card B | Seven complete cycles (including post-restart cycles): raw CMD0/8 passed; stock 20 MHz max hit SCR timeout 0x107, 400 kHz max after raw probes gave ESP_OK every time, capacity 7,744,512 × 512 bytes (~4 GB nominal). | A workable configuration identified. Speed and preconditioning are confounded; do not claim a definitive root cause or that every card works. |

CMD52/CMD5 unsupported logs are not the observed failure stage for these
ordinary memory cards. CRC verification remains enabled. Product acceptance
must not bypass integrity errors.

The independent diagnostic application used the same GPIOs, raw GPIO SPI
probes with CS high during startup clocks, then stock IDF SPI3 card
initialization at two frequency caps. It did not mount FAT, write user
sectors, initialize NVS or change the physical RTC. The Windows tool first
validated the factory partition (0x10000, size 0x177000), verified a backup of
the existing APP region, recorded MAC and partition-table hash locally, and
wrote only the diagnostic APP. The original recovery remains on the operator
PC; never publish or overwrite it.

## 5. Evidence of successful operating-firmware retest — 23 December

The isolated **pilot.15-sdbench.1** engineering APP candidate was built from the
delivered merge snapshot with only SD source and build APP descriptor
changed. It retains the wire-reported pilot.15 protocol and Tester
compatibility; it is not an identical pilot.15 release image. The
[exact archived patch](sd-bench-source/SD-Bench-Source.patch) is recorded
here, **not applied to the active firmware tree** by this documentation PR.

Implementation: stabilize 1.5 s, raw CMD0/CMD8 conditioning at the two
successful test timings, cap IDF SPI3 at **400 kHz**, no format on failure,
at most two mount attempts with controlled SPI cleanup and logging. RTC,
DS18B20 pin map, Ethernet network code and SIM800L unchanged.

Reviewed Hardware Tester screenshot, 13:45 Cairo, redacted transcription:

```text
SD precondition half-us=20 CMD0=01 CMD8=01 echo=01aa
SD precondition half-us=5 CMD0=01 CMD8=01 echo=01aa
SD mount attempt=1 result=ESP_OK (0x0)
SD mounted=1 timeTrusted=1 queued=0
RTC readable=1 commissioned=1 timeTrusted=1
Four Direct probe rows: status=0, temperatures approximately 21.6–21.8 °C
```

The screenshot shows command outputs crossing section boundaries at boot
(e.g. status capture incomplete); conclusions above use visible positive
lines and probe rows, not the overall Tester automatic disposition/security
gate. This is a **reviewed partial PASS for SD initialization with card B**,
including readiness of the operating queue open/peek path; no offline
samples were queued on the unbound board. It is **not** evidence of sector
write durability, full queue behavior, automatic replay or installed-power
performance.

### Reproducibility and artifact traceability

| Delivered artifact | SHA-256 | Size / verification |
|---|---|---|
| BIO-EMS-0.22.0-Direct-16-Bench-0776eb2ba3b9.zip | a12294d0ac7cf179f62569bd05089d9d458ab2abab26008042528da5507f72b5 | 320,886,013 bytes; earlier delivery record, not rehashed here |
| BIO-EMS-SD-Diagnostic-pilot15.zip | 9ed21bbc8dda57ed155e610f9430e1dfd6c409e91fce827abce17581ae3ec634 | 13,143,322 bytes; retrieved and verified |
| diagnostic APP | 81eb849a8ddd42408bb712d7cb9faea005e1a6bfa866c182bbe2c48e781ada26 | 231,536 bytes; image checksum/validation hash valid, board boot observed |
| BIO-EMS-pilot15-SD-Operating-Bench.zip | 502e0e7bd507d642ea46bb02a7c17553c7e54bab6bc0dbb3a163cbaf5150bda5 | 858,604 bytes; retrieved and verified |
| SD operating bench APP | e961652d6c5d392a35a7f51484ed9326ab6204302b6cb3e149d4df2a8a95c073 | 1,375,936 bytes; valid image checksum/hash, fits factory partition, board boot and mount observed |

Archived materials: [independent diagnostic source](diagnostic-source/source),
[diagnostic instructions](diagnostic-source/README.txt),
[operating patch](sd-bench-source/SD-Bench-Source.patch),
[host SD lifecycle fixture](sd-bench-source/host-sd-test),
[operating candidate instructions](sd-bench-source/README-SD-BENCH.txt).
These are the exact selected source/helper files from the verified private
packages; no executable binary, flash backup, card data, raw log or screenshot
is committed. ESP-IDF v5.5.5 commit
`b774170ff46c393eeb5e495ea37936038d3f4f4f`.
Actual operating APP cross-build, six host regression tests (UART, Direct
history, DS18B20 map, queue, RTC/GSM, TLS) and the SD mocked lifecycle fixture
passed. Flash/restore helpers exercised with simulated flasher; actual
diagnostic and candidate flashing were subsequently observed via board logs.
Do not distribute a rebuilt APP as the identical artifact without verifying
its hash; the candidate is not in a governed signed release manifest.

## 6. Next module tests and integration acceptance (OPEN)

1. W5500 Ethernet (verified breakout power/logic, same SPI2 signal map
   MOSI11/MISO13/SCK12/CS10), then actual authenticated application delivery.
2. Wi-Fi and Ethernet/Wi-Fi/BLE fallback and recovery on the installed Windows
   host; prove each path with fresh data and transport status (HW-01/HW-02).
3. SIM800L independent supply, registration, actual authorized SMS receipt and
   automatic alarm failover; do not confuse with retired sensor interface.
4. SD write/replay after binding the board to a **test** client and enabling
   offline storage (HW-06/HW-07), detailed below. Keep card B and approved
   wiring. Full-circuit rail/brownout, backup, endurance and field acceptance
   still open.

### Offline recording and retrieval test — planned, not executed

- Prerequisites: approved test installation, valid Direct bus/ROM mapping,
  enabled offline storage policy, trusted UTC, SD mounted=1, queue empty,
  stable power, successful authenticated live readings. Record sample
  interval, expected probe count, baseline last original timestamp/ID,
  current firmware/app/manifest, card and binding identification privately.
- On the isolated test assembly, interrupt **all** application paths
  (Ethernet, Wi-Fi, and BLE if enabled) without cutting Main/card power.
  Do not merely disconnect Ethernet while Wi-Fi fallback still delivers.
- Maintain acquisition for at least 30 minutes. Use local read-only USB
  `storage` / Tester diagnostics to observe queue count increasing and the
  trusted clock. Count records/samples, not simply number of probes; readings
  can be grouped up to four per sample.
- While disconnected, perform a controlled Main restart (keep SD fitted)
  and verify RTC trusted time, card mounts and pre-existing queued data
  survives; do not remove an energized card. Record reboot interruption
  separately; make no assumption about samples taken during power-off.
- Restore authorized connectivity. Observe replay with original UTC,
  original sample IDs/binding and expected per-probe values, then fresh
  live traffic. Verify queue drains only after authenticated acknowledgements,
  no missing/duplicate backend processing, chronological evidence and
  queued=0 at end. Check actual backend/history export in addition to display.
- Retest outage during replay/ack and server restart; verify retry is safe.
  Then execute absent-card/full/read-only/corruption, retained data,
  near-full and reinsertion/recovery scenarios on approved disposable
  test media, without auto-format or destructive actions on real history.

Pass requires complete evidence of the above, documented counts/timestamps
and bounded expected losses with explicit exceptions. Initial mount or
successful diagnostic is not sufficient. See
[SD replay guide](../../../current/SD-OFFLINE-REPLAY.md) and
[qualification gates](../../../current/QUALIFICATION-AND-ACCEPTANCE.md).
