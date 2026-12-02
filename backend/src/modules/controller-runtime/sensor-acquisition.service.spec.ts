import { describe, expect, it } from "vitest";
import type * as Sync from "../controller-sync/offline-critical-config.contract";
import * as Acquisition from "./sensor-acquisition.service";

const SITE_UUID = "e70cb67a-0ab0-4e57-ac61-d6142990ca37";

const bundle: Sync.OfflineCriticalConfigBundle = {
  contract_version: 1,
  config_version: 8,
  site_uuid: SITE_UUID,
  device_id: "ZC-FW-001",
  issued_at: "2026-08-31T16:20:00Z",
  sensors: [
    {
      sensor_uuid: "8ae946c2-1424-44e8-b98d-ae2fd2f2273e",
      device_id: "ZC-FW-001",
      channel: 1,
      enabled: true,
      alarm_low: 2,
      alarm_high: 8,
      critical_delay_seconds: 30,
    },
    {
      sensor_uuid: "9b76a557-83e6-4f0d-a0cb-fc2bb29f3d22",
      device_id: "ZC-FW-001",
      channel: 2,
      enabled: true,
      alarm_low: 2,
      alarm_high: 8,
      critical_delay_seconds: 30,
    },
  ],
  sms_failover: {
    enabled: false,
    primary_unavailable_after_seconds: 300,
  },
  sms_targets: [],
  critical_escalation_steps: [],
};

function reader(values: Map<number, number | null>): Acquisition.Ds18b20Reader {
  return {
    readCelsius: ({ channel }) => values.get(channel) ?? null,
  };
}

function acquire(sensorReader: Acquisition.Ds18b20Reader, sampledAt = "2026-08-31T16:21:00Z") {
  return Acquisition.acquireConfiguredSensors(bundle, sensorReader, sampledAt);
}

describe("controller sensor acquisition", () => {
  it("keeps stable sensor identity and one cycle timestamp", () => {
    const values = new Map([
      [1, 5.25],
      [2, 6.5],
    ]);
    const cycle = acquire(reader(values));

    expect(cycle.samples).toEqual([
      {
        sensor_uuid: bundle.sensors[0].sensor_uuid,
        device_id: "ZC-FW-001",
        channel: 1,
        sampled_at: cycle.sampled_at,
        status: "OK",
        value_celsius: 5.25,
      },
      {
        sensor_uuid: bundle.sensors[1].sensor_uuid,
        device_id: "ZC-FW-001",
        channel: 2,
        sampled_at: cycle.sampled_at,
        status: "OK",
        value_celsius: 6.5,
      },
    ]);
  });

  it("marks null and -127 as disconnected", () => {
    const nullCycle = acquire(reader(new Map([[1, null]])));
    expect(nullCycle.samples[0]).toMatchObject({
      status: "DISCONNECTED",
      value_celsius: null,
    });

    const sentinelCycle = acquire(reader(new Map([[1, -127]])));
    expect(sentinelCycle.samples[0]).toMatchObject({
      status: "DISCONNECTED",
      value_celsius: null,
    });
  });

  it("rejects non-finite and out-of-range values", () => {
    const invalidValues = [Number.NaN, Number.POSITIVE_INFINITY, -56, 126];

    for (const value of invalidValues) {
      const cycle = acquire(reader(new Map([[1, value]])));
      expect(cycle.samples[0]).toMatchObject({
        status: "INVALID",
        value_celsius: null,
      });
    }
  });

  it("isolates reader exceptions to the affected sensor", () => {
    const throwingReader: Acquisition.Ds18b20Reader = {
      readCelsius: ({ channel }) => {
        if (channel === 1) {
          throw new Error("bus fault");
        }
        return 4.5;
      },
    };

    const cycle = acquire(throwingReader);
    expect(cycle.samples[0]).toMatchObject({
      status: "READ_ERROR",
      value_celsius: null,
    });
    expect(cycle.samples[1]).toMatchObject({
      status: "OK",
      value_celsius: 4.5,
    });
  });

  it("rejects invalid timestamps before reading hardware", () => {
    let reads = 0;
    const countingReader: Acquisition.Ds18b20Reader = {
      readCelsius: () => {
        reads += 1;
        return 5;
      },
    };

    expect(() => acquire(countingReader, "not-a-time")).toThrow();
    expect(reads).toBe(0);
  });
});
