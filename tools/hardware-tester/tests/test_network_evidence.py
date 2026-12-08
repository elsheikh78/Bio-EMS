import unittest
from datetime import datetime, timedelta, timezone
from network_evidence import ACTIONS, NetworkEvidence


def instant(seconds):
    return (datetime(2026, 12, 7, tzinfo=timezone.utc) + timedelta(seconds=seconds)).isoformat()


def mark(track, action, second):
    track.record({"kind": "operator_action", "action": action, "observedAt": instant(second)})


def health(track, transport, second, receipt=None, applied=1):
    track.record({"transport": transport, "receivedAt": instant(second if receipt is None else receipt),
                  "observedAt": instant(second), "revision": 1, "appliedRevision": applied})


def samples(track, second, sample_second, codes=("T1", "T2")):
    track.record({"kind": "latest_temperature_snapshot", "observedAt": instant(second),
                  "readings": [{"sensor": sensor, "time": instant(sample_second)} for sensor in codes]})


class NetworkEvidenceTests(unittest.TestCase):
    def test_full_sequence(self):
        track = NetworkEvidence(["T2", "T1"])
        for index, (action, transport) in enumerate(ACTIONS):
            seconds = 10 * (index + 1)
            if action == "BLE restored":
                mark(track, "BLE removed", seconds - 2)
            mark(track, action, seconds)
            health(track, transport, seconds + 1)
            samples(track, seconds + 3, seconds + 2)
        result = track.summary()
        self.assertEqual(result["status"], "observed")
        self.assertEqual(result["expectedSensors"], ["T1", "T2"])
        self.assertIn("no per-sample", result["limitations"])

    def test_rejects_wrong_link_old_health_wrong_revision_and_incomplete_samples(self):
        track = NetworkEvidence(["T1", "T2"])
        mark(track, "Ethernet baseline", 10)
        for index, options in enumerate([("wifi", 12, 1), ("ethernet", 10, 1), ("ethernet", 16, None)]):
            link, receipt, revision = options
            health(track, link, 12 + index * 4, receipt, revision)
            samples(track, 14 + index * 4, 13 + index * 4)
            self.assertEqual(track.summary()["stages"][0]["status"], "inconclusive")
        health(track, "ethernet", 25)
        samples(track, 28, 27, ("T1",))
        self.assertEqual(track.summary()["stages"][0]["status"], "inconclusive")
        samples(track, 30, 10)
        self.assertEqual(track.summary()["stages"][0]["status"], "inconclusive")
        samples(track, 32, 31)
        self.assertEqual(track.summary()["stages"][0]["status"], "observed")

    def test_marking_before_evidence_does_not_pass_prior_stage(self):
        track = NetworkEvidence(["T1"])
        mark(track, "Ethernet baseline", 1)
        mark(track, "Ethernet removed", 2)
        self.assertEqual(track.summary()["stages"][0]["reason"], "next_action_before_evidence")

    def test_window_and_out_of_order(self):
        track = NetworkEvidence(["T1"], window_seconds=10)
        mark(track, "Ethernet baseline", 1)
        health(track, "ethernet", 12)
        mark(track, "Wi-Fi removed", 20)
        self.assertEqual([s["reason"] for s in track.summary()["stages"]],
                         ["observation_window_elapsed", "invalid_time_or_sequence"])

    def test_ble_restore_requires_physical_removal_marker(self):
        track = NetworkEvidence(["T1", "T2"])
        for index, (action, transport) in enumerate(ACTIONS[:4]):
            seconds = 10 * (index + 1)
            mark(track, action, seconds)
            health(track, transport, seconds + 1)
            samples(track, seconds + 3, seconds + 2)
        self.assertEqual(track.summary()["stages"][-1]["reason"], "invalid_time_or_sequence")
