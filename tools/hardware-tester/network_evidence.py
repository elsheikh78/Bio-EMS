"""Conservative, read-only correlation of observed link state and sensor freshness."""
from datetime import datetime, timedelta

ACTIONS = (
    ("Ethernet baseline", "ethernet"),
    ("Ethernet removed", "wifi"),
    ("Wi-Fi removed", "bluetooth"),
    ("BLE restored", "bluetooth"),
    ("Wi-Fi restored", "wifi"),
    ("Ethernet restored", "ethernet"),
)


def timestamp(value):
    if not isinstance(value, str):
        return None
    try:
        result = datetime.fromisoformat(value.replace("Z", "+00:00"))
        return result if result.utcoffset() is not None else None
    except ValueError:
        return None


class NetworkEvidence:
    def __init__(self, sensors, window_seconds=120):
        self.sensors = frozenset(sensors)
        if not self.sensors or "" in self.sensors or window_seconds <= 0:
            raise ValueError("Expected sensor codes and a positive observation window are required")
        self.window = timedelta(seconds=window_seconds)
        self.stages = []
        self.last_samples = {}
        self.health = None
        self.ble_removal = None

    def record(self, row):
        kind = row.get("kind")
        observed = timestamp(row.get("observedAt"))
        if kind == "operator_action":
            if self.stages and self.stages[-1]["status"] == "pending":
                self.stages[-1].update(status="inconclusive", reason="next_action_before_evidence")
            action = row.get("action")
            if action == "BLE removed":  # Physical marker; lack of a heartbeat cannot prove offline.
                self.health = None
                if (observed and len(self.stages) == 3 and
                        self.stages[-1]["status"] == "observed" and
                        observed > timestamp(self.stages[-1]["markedAt"])):
                    self.ble_removal = observed
                return
            stage_index = len(self.stages)
            expected = ACTIONS[stage_index] if stage_index < len(ACTIONS) else (None, None)
            previous_mark = timestamp(self.stages[-1]["markedAt"]) if self.stages else None
            valid = bool(observed and action == expected[0] and
                         (not previous_mark or observed > previous_mark) and
                         (action != "BLE restored" or self.ble_removal and observed > self.ble_removal))
            stage = {
                "action": action, "markedAt": row.get("observedAt"), "expectedTransport": expected[1],
                "status": "pending" if valid else "inconclusive",
            }
            if not valid:
                stage["reason"] = "invalid_time_or_sequence"
            self.stages.append(stage)
            self.health = None
            return
        if not self.stages or self.stages[-1]["status"] != "pending" or not observed:
            return
        stage = self.stages[-1]
        marked = timestamp(stage["markedAt"])
        if observed > marked + self.window:
            stage.update(status="inconclusive", reason="observation_window_elapsed")
            return
        if observed < marked:
            return
        if kind != "latest_temperature_snapshot":
            received = timestamp(row.get("receivedAt"))
            if (received and marked < received <= observed and
                    row.get("transport") == stage["expectedTransport"] and
                    row.get("revision") is not None and
                    row.get("revision") == row.get("appliedRevision") and not row.get("policyError")):
                self.health = (received, observed)
            else:
                self.health = None
            return
        if not self.health or not self.health[1] <= observed:
            return
        fresh = {}
        for reading in row.get("readings", ()):
            sensor = reading.get("sensor")
            sample = timestamp(reading.get("time"))
            if (sensor in self.sensors and sample and marked < sample <= observed
                    and sample > self.last_samples.get(sensor, marked)):
                fresh[sensor] = max(sample, fresh.get(sensor, sample))
        if not self.sensors.issubset(fresh):
            return
        self.last_samples = fresh
        stage.update(status="observed", controllerReceivedAt=self.health[0].isoformat(),
                     sensorTimes={sensor: value.isoformat() for sensor, value in sorted(fresh.items())})

    def summary(self):
        results = [dict(stage) for stage in self.stages]
        for stage in results:
            if stage["status"] == "pending":
                stage.update(status="inconclusive", reason="session_ended_before_evidence")
        return {
            "kind": "network_evidence_summary",
            "status": "observed" if len(results) == len(ACTIONS) and
            all(stage["status"] == "observed" for stage in results) else "inconclusive",
            "expectedSensors": sorted(self.sensors),
            "bleRemovalMarkedAt": self.ble_removal.isoformat() if self.ble_removal else None,
            "stages": results,
            "limitations": "Correlated latest snapshots only; no per-sample route, ACK, loss or duplicate verdict.",
        }
