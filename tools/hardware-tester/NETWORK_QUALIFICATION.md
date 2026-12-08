# Verify network transitions without a USB connection

Use tab **8 Network observations** with an already commissioned Main. This is a
software-assisted observation, not an HQT-5 hardware verdict.

1. Install the matching client platform and the Windows Hardware Tester package.
   On a new Main, flash the approved firmware and complete **System Owner >
   Device provisioning > Flash & Bind** over USB. That initial procedure installs
   the trust material and identifies the device. There is no wireless first
   commissioning in this build. Register and map the sensors.
2. As ADMIN, open **Main connections & battery** in the client platform. With
   the Main connected over its initial IP path, enable Ethernet, Wi-Fi and BLE,
   enter the Wi-Fi credentials, and verify that Main applies the saved revision.
   Ethernet uses DHCP; BLE requires the Windows adapter and bundled relay.
   Never disable all three paths in settings.
3. Power off before disconnecting USB and reconnecting approved assembly power.
   Keep the backend running. Leave USB disconnected throughout the test.
4. In tab 8 use the certificate-matching local HTTPS address, the ADMIN username
   and password, and the CA file if necessary. Use **Login / discover** and
   choose the correct Main. Enter the assembly serial number, operator, and
   the comma-separated codes of the temperature sensors expected on this unit.
   Choose a new JSONL path. Never disable certificate checks.
5. Mark **Ethernet baseline**. Wait for stage evidence marked `observed` before
   moving on. Physically disconnect Ethernet, mark **Ethernet removed**, and
   wait for Wi-Fi evidence. Isolate the Main from Wi-Fi without stopping the
   backend, mark **Wi-Fi removed**, and wait for Bluetooth evidence.
6. Physically remove the BLE path and mark **BLE removed**. This is an operator
   record, not automatic proof of an outage. Restore BLE and mark **BLE restored**.
   Restore Wi-Fi, then Ethernet, marking each action and waiting for its entry.
   Stop to write the summary. A stage with no fresh evidence within 120 seconds,
   or superseded by the next action, is inconclusive. Retry in a new session if
   needed. Use the same time basis on Main and the Windows host.
7. Attach the JSONL and the independent physical observations to the applicable
   HQT-5 results. A software observation requires fresh controller state with
   the expected link and applied settings revision, plus a newer snapshot for
   each expected sensor. It does not attribute individual samples to a link,
   count lost or duplicate samples, prove an acknowledgement at the Main, or
   automatically pass any physical test.

## Receipt evidence boundary

The controller telemetry ingress stores accepted sample IDs for deduplication,
and the Main validates relay acknowledgements. Tab 8 reads the dashboard
snapshots and controller health, not the ingress receipt store or the Main's
acknowledgement history. A snapshot therefore cannot establish loss counts,
prove a returned acknowledgement, or attribute a sample to its exact path.
