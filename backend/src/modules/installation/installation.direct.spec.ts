import { describe, expect, it } from "vitest";
import { installationSnapshotSchema } from "./installation.schema";

const rom = (probe: number) => {
  const bytes = [0x28, probe, 0, 0, 0, 0, 0];
  let crc = 0;
  for (const value of bytes) {
    crc ^= value;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ (crc & 1 ? 0x8c : 0);
  }
  return [...bytes, crc]
    .map((value) => value.toString(16).padStart(2, "0"))
    .join("")
    .toUpperCase();
};

const direct = (count: number) => {
  const mappings = Array.from({ length: count }, (_, i) => ({
    areaCode: "COLD",
    telemetryCode: "T" + (i + 1),
    channel: i + 1,
    sensorBus: (i % 8) + 1,
    sensorRom: rom(i + 1),
  }));
  return {
    companyName: "BIO Egypt",
    sites: [
      {
        code: "MANIAL",
        name: "Manial",
        timezone: "Africa/Cairo",
        areas: [
          {
            code: "COLD",
            name: "Cold Room",
            telemetries: mappings.map(({ telemetryCode }) => ({
              code: telemetryCode,
              name: telemetryCode,
              type: "TEMPERATURE",
              unit: "°C",
            })),
          },
        ],
      },
    ],
    devices: [
      {
        deviceId: "D001",
        siteCode: "MANIAL",
        type: "zone-controller",
        protocol: "mqtt",
        sensorAcquisition: "direct-ds18b20",
        firmwareVersion: "0.1.0-pilot.15",
        mappings,
      },
    ],
  };
};

describe("Direct DS18B20 installation configuration", () => {
  it.each([8, 16])(
    "keeps stable bus and ROM metadata for %d probes without an RS485 module",
    (count) => {
      const input = direct(count);
      const [device] = installationSnapshotSchema.parse(input).devices;
      expect(device).not.toHaveProperty("simModules");
      expect(device?.mappings).toEqual(input.devices[0]?.mappings);
    }
  );

  it.each(["0.1.0-pilot.13", "0.1.0-pilot.14", "0.1.0-pilot.15", "0.1.0-pilot.12"])(
    "checks Direct firmware compatibility for %s",
    (firmwareVersion) => {
      const input = direct(1);
      input.devices[0]!.firmwareVersion = firmwareVersion;
      expect(installationSnapshotSchema.safeParse(input).success).toBe(
        firmwareVersion !== "0.1.0-pilot.12"
      );
    }
  );

  it("rejects a 17th channel, RS485 fields, duplicate ROMs, bad CRC and unsupported telemetry", () => {
    expect(installationSnapshotSchema.safeParse(direct(17)).success).toBe(false);
    const sim = direct(1);
    Object.assign(sim.devices[0]!, { simModules: 1 });
    expect(installationSnapshotSchema.safeParse(sim).success).toBe(false);
    const duplicate = direct(2);
    duplicate.devices[0]!.mappings[1]!.sensorRom = duplicate.devices[0]!.mappings[0]!.sensorRom;
    expect(installationSnapshotSchema.safeParse(duplicate).success).toBe(false);
    const crc = direct(1);
    crc.devices[0]!.mappings[0]!.sensorRom = "2801000000000000";
    expect(installationSnapshotSchema.safeParse(crc).success).toBe(false);
    const nonTemperature = direct(1);
    nonTemperature.sites[0]!.areas[0]!.telemetries[0]!.type = "DOOR";
    expect(installationSnapshotSchema.safeParse(nonTemperature).success).toBe(false);
  });
});
