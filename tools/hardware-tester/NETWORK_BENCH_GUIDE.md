# Direct-16 network bench (candidate pilot.15-netbench.1)

This is a pre-Client bench session, not customer deployment or validation. It uses
the same W5500, Wi-Fi, BLE, HTTPS + AES-GCM exchange and priority algorithm as
the operating Main. A transient PC receiver accepts only its session token
and the UID read via USB; the actual controller's subsequent authenticated
sample confirms the receipt of the previous ACK. The operator can observe
live physical probes and record the transport transition sequence. No
production Client, provisioning, credentials, history writes, policy updates
or SMS are necessary for this network-specific mode. A separate SD replay
and automatic alarm/SMS qualification remains required with the Client.

## Build and restore

1. Candidate builds with ESP-IDF v5.5.5:
   `idf.py -DBIOEMS_NETWORK_BENCH=ON set-target esp32s3`; then
   `idf.py -DBIOEMS_NETWORK_BENCH=ON build`.
2. Includes the exact previously tested SD raw preconditioning and 400 kHz
   candidate. Keep the second successful microSD card and commissioned RTC.
   The candidate is APP only; verify MAC, existing partition table, current
   SD bench image hash and preserved recovery. No erase or partition writes.
3. Start Hardware Tester, select working COM in Test setup; open tab 8 Network
   bench. The previous operational firmware can be restored with the earlier
   SD bench installer and existing backup. Do not deploy the candidate.
4. Windows must have a compatible Bluetooth LE adapter. Test using a private
   wired LAN PC address on a router whose 2.4 GHz Wi-Fi can be interrupted
   independently; no public listener or port forwarding. Select a single
   BIOEMS-Main near the PC so BLE discovery cannot be ambiguous.
5. Enter the local test SSID and password directly in the tester, expected
   count 4 for Ahmed's current assembly. TLS certificates and encryption
   tokens are per session and configuration lives only in controller RAM.
   Only an unbound board with trusted RTC and mounted SD accepts activation.
   Do not paste credentials in chat. Allow Windows firewall only on private LAN.

## Physical sequence
Keep Main powered continuously. USB is used only for volatile setup; COM is
closed immediately afterwards. USB may remain for power but does not carry
test data. Do not attach two competing 5 V sources. Verify W5500 breakout
voltage rating and 3.3 V signal safety before connecting.
1. Ethernet, Wi-Fi and BLE enabled; observe Ethernet.
2. Pull W5500 RJ45 at Main; observe Wi-Fi.
3. Disable only the test Wi-Fi AP; observe BLE.
4. Disable PC Bluetooth, leave Main powered, observe no authenticated
   delivery for 60 seconds after last traffic.
5. Restore PC Bluetooth only; observe BLE.
6. Restore 2.4 GHz Wi-Fi; observe Wi-Fi.
7. Reconnect RJ45; observe Ethernet.
Use "Begin next stage" immediately before each action. Three complete scans
of the same valid inventory with controller-confirmed ACKs are required per
connected stage; failed or incomplete stages cannot be skipped. Evidence is
JSON with original sensor ROM, measurement, device and receiver timestamps,
ingress, peer, sequence, stage, and acknowledgement. It is bench scope only;
do not claim zero delivery delay. Stop, export, and reset Main to clear the
session; then restore the approved operating SD bench APP.

## Verification limits
Host tests exercise actual TLS socket and certificate, authenticated BLE frame
processing, receipt matching, rejection of forged/wrong-route frames, and
off-line gate. Linux-host test success is not proof of Windows WinRT BLE,
SPI hardware, ESP32 runtime, or link transition operation. Physical evidence
is required for every stage. No production approval or automatic SMS/replay
acceptance is granted. The network bench does not save sensor samples to
the operating SD queue; that integration is a subsequent separate test.
