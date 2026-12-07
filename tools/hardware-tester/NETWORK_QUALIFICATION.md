# Operational network observations (development candidate)

This panel does not replace HQT-5 or certify hardware. Existing USB QC remains available.

1. Install matching client backend and manufacturer tools. Flash Nano bench.2 and Main pilot.12 using the operating firmware guide, with external board power isolated.
2. Use System Owner > Device provisioning > Flash & Bind for initial commissioning over USB. Configure the local HTTPS endpoint and an initial IP path. Register/map sensors. Verify authenticated health.
3. Open Main connections & battery as ADMIN; enable Ethernet, Wi-Fi and BLE, enter Wi-Fi credentials, save and verify the applied revision. Ethernet uses DHCP. BLE requires the Windows adapter and bundled relay. Keep at least one path enabled.
4. Power off before removing board USB and reconnecting approved assembly power. Do not energise unresolved hardware holds.
5. On the same Windows host, open tab 8. Supply certificate-matching HTTPS loopback origin, active binding UUID, valid ADMIN bearer token and CA file if required. Choose a new JSONL evidence file. Never bypass TLS verification.
6. Record Ethernet baseline, disconnect Main Ethernet, isolate Main Wi-Fi, remove BLE adapter, then restore in reverse. Keep backend running. Compare fresh receivedAt timestamps and transport; unchanged timestamps or API errors are not proof of offline state or successful delivery.
7. Verify actual fresh sensor readings in the client dashboard separately. Record operator fault-action timestamps and physical evidence in HQT-5. This candidate does not establish per-sample transport, ACK receipt at Main, loss/duplicate counts or automatic PASS.

Open gates: operator-friendly login and binding discovery, sensor acquisition and receipt evidence, fault markers, integrated report, packaging/CI and physical tests. Do not distribute this candidate as a completed qualification package.
