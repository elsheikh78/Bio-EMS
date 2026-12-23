# Direct-16 microSD offline telemetry and replay

The ESP32-S3 captures valid mapped Direct readings in groups of up to four.
Each queued sample preserves the original time and binding identity. Offline
logging requires trusted time, valid Direct mapping, enabled buffering,
a mounted card and room in the bounded queue. The card is not a live alarm
database and there is no implied retention time in hours.

On authenticated reconnection the controller sends queued values as
`REPLAY`. Backend history may record them; it does not treat history as fresh
readings or trigger live sensor alarms. Entries remain until accepted and
locally acknowledged. A lost acknowledgement may lead to a retry; FAT, local
acknowledgement and Influx are not one transaction.

Do not remove or rewrite card files while powered. In a controlled replacement,
preserve the original SD and verify how old-binding records are handled before
writing any fresh records. A mismatched binding, corrupt record, full queue,
or missing trusted time requires explicit handling, not a format or erase.

Verify no-connection recording, reboot, trusted UTC, original timestamps,
replay and acknowledgement loss on the actual board/card. `storage` reports
mount/pending state. Replay of a temperature sample does not prove that SMS
failover, RTC battery backup or platform health reporting passed.

The [23 December bench evidence and detailed offline recording/retrieval test plan](../hardware/evidence/DIRECT-16-BENCH-2026-12-23/README.md#offline-recording-and-retrieval-test--planned-not-executed) records a successful initial mount on a separate 400 kHz bench candidate, not replay acceptance.

For earlier RS485 implementation details, see the [historical snapshot](../archive/2026-10-28-pre-audit/docs/current/SD-OFFLINE-REPLAY.md).
