import { describe, expect, it } from "vitest";
import {
  buildSnapshot,
  builderStateFromSnapshot,
  nextAreaCode,
  nextDeviceCode,
  nextTelemetryCode,
  validBuilder,
} from "./InstallationBuilder.model";
import type { InstallationContext } from "./contracts";

const context: InstallationContext = {
  installationId: "11111111-1111-4111-8111-111111111111",
  source: "INSTALLER_PROVISIONING_RECEIPT",
  customer: { id: 1, code: "BIO-EGYPT", name: "Bio Egypt" },
  site: {
    id: 2,
    code: "elmanial-001",
    name: "El Manial",
    location: "Cairo",
    timezone: "Africa/Cairo",
  },
};

describe("InstallationBuilder identifiers and snapshot", () => {
  it("generates collision-free sequential identifiers", () => {
    const areas = [
      {
        code: "A01",
        name: "Cold Room",
        telemetries: [
          {
            code: "S1",
            name: "Temperature 1",
            type: "TEMPERATURE" as const,
            unit: "°C",
            deviceId: "D001",
            channel: 1,
            warningDelaySeconds: 0,
            criticalDelaySeconds: 0,
            calibrationOffset: 0,
          },
          {
            code: "S2",
            name: "Temperature 2",
            type: "TEMPERATURE" as const,
            unit: "°C",
            deviceId: "D001",
            channel: 2,
            warningDelaySeconds: 0,
            criticalDelaySeconds: 0,
            calibrationOffset: 0,
          },
        ],
      },
    ];

    expect(nextAreaCode(areas)).toBe("A02");
    expect(nextTelemetryCode(areas)).toBe("S3");
    expect(nextDeviceCode([{ deviceId: "D001" }])).toBe("D002");
  });

  it("loads an existing partial installation without losing its identity", () => {
    const state = builderStateFromSnapshot(
      {
        sites: [
          {
            code: "elmanial-001",
            name: "El Manial",
            areas: [
              {
                code: "cold-room",
                name: "Cold Room",
                telemetries: [
                  {
                    code: "S1",
                    name: "Temperature 1",
                    type: "TEMPERATURE",
                    unit: "°C",
                    warningDelaySeconds: 0,
                    criticalDelaySeconds: 0,
                    calibrationOffset: 0,
                  },
                ],
              },
            ],
          },
        ],
        devices: [
          {
            deviceId: "D001",
            siteCode: "elmanial-001",
            mappings: [
              {
                areaCode: "cold-room",
                telemetryCode: "S1",
                channel: 1,
              },
            ],
          },
        ],
      },
      "elmanial-001",
    );

    expect(state.devices).toEqual([{ deviceId: "D001" }]);
    expect(state.areas[0]).toMatchObject({
      code: "cold-room",
      telemetries: [{ code: "S1", deviceId: "D001", channel: 1 }],
    });
    expect(nextTelemetryCode(state.areas)).toBe("S2");
  });

  it("builds one governed logical snapshot before device provisioning", () => {
    const areas = [
      {
        code: "A01",
        name: "Cold Room",
        telemetries: [
          {
            code: "S1",
            name: "Temperature 1",
            type: "TEMPERATURE" as const,
            unit: "°C",
            deviceId: "D001",
            channel: 1,
            warningDelaySeconds: 0,
            criticalDelaySeconds: 0,
            calibrationOffset: 0,
          },
        ],
      },
    ];
    const snapshot = buildSnapshot(context, areas, [{ deviceId: "D001" }]);

    expect(snapshot).toMatchObject({
      companyName: "Bio Egypt",
      sites: [
        {
          code: "elmanial-001",
          name: "El Manial",
          areas: [
            {
              code: "A01",
              telemetries: [{ code: "S1", type: "TEMPERATURE" }],
            },
          ],
        },
      ],
      devices: [
        {
          deviceId: "D001",
          siteCode: "elmanial-001",
          mappings: [{ areaCode: "A01", telemetryCode: "S1", channel: 1 }],
        },
      ],
    });
  });

  it("maps only fitted SIM-D4 channels while allowing partially populated modules", () => {
    const sensor = (channel: number) => ({
      code: `S${channel}`,
      name: `Probe ${channel}`,
      type: "TEMPERATURE" as const,
      unit: "°C",
      deviceId: "D001",
      channel,
      warningDelaySeconds: 0,
      criticalDelaySeconds: 0,
      calibrationOffset: 0,
    });
    const areas = [
      { code: "A01", name: "Cold Room", telemetries: [sensor(1), sensor(4)] },
    ];
    expect(validBuilder(areas, [{ deviceId: "D001", simModules: 1 }])).toBe(
      true,
    );
    areas[0].telemetries.push(sensor(5));
    expect(validBuilder(areas, [{ deviceId: "D001", simModules: 1 }])).toBe(
      false,
    );
    expect(validBuilder(areas, [{ deviceId: "D001", simModules: 2 }])).toBe(
      true,
    );
    areas[0].telemetries.push(sensor(16));
    expect(validBuilder(areas, [{ deviceId: "D001", simModules: 3 }])).toBe(
      false,
    );
    expect(validBuilder(areas, [{ deviceId: "D001", simModules: 4 }])).toBe(
      true,
    );
    expect(
      buildSnapshot(context, areas, [{ deviceId: "D001", simModules: 4 }])
        .devices[0],
    ).toMatchObject({
      simModules: 4,
      mappings: [
        { channel: 1 },
        { channel: 4 },
        { channel: 5 },
        { channel: 16 },
      ],
    });
  });

  it("keeps temperature alarm limits ordered in the installation draft", () => {
    const telemetry = {
      code: "T1",
      name: "Cold room",
      type: "TEMPERATURE" as const,
      unit: "°C",
      deviceId: "D001",
      channel: 1,
      warningDelaySeconds: 0,
      criticalDelaySeconds: 0,
      calibrationOffset: 0,
      alarmLow: 0,
      warningLow: 2,
      warningHigh: 7,
      alarmHigh: 8,
    };
    const areas = [
      { code: "A01", name: "Cold room", telemetries: [telemetry] },
    ];
    const devices = [{ deviceId: "D001", simModules: 1 }];
    expect(validBuilder(areas, devices)).toBe(true);
    expect(
      buildSnapshot(context, areas, devices).sites[0].areas[0].telemetries[0],
    ).toMatchObject({
      alarmLow: 0,
      warningLow: 2,
      warningHigh: 7,
      alarmHigh: 8,
    });
    telemetry.warningHigh = 9;
    expect(validBuilder(areas, devices)).toBe(false);
  });
});

describe("Direct DS18B20 installation builder", () => {
  it("starts in Direct mode and round-trips 1-Wire slot metadata without SIM-D4", () => {
    const { devices } = builderStateFromSnapshot(undefined, context.site.code);
    expect(devices).toEqual([
      { deviceId: "D001", sensorAcquisition: "direct-ds18b20" },
    ]);
    const areas = [
      {
        code: "A01",
        name: "Cold room",
        telemetries: [
          {
            code: "S1",
            name: "Probe",
            type: "TEMPERATURE" as const,
            unit: "°C",
            deviceId: "D001",
            channel: 16,
            sensorBus: 8,
            sensorRom: "2801000000000029",
            warningDelaySeconds: 0,
            criticalDelaySeconds: 0,
            calibrationOffset: 0,
          },
        ],
      },
    ];
    expect(validBuilder(areas, devices)).toBe(true);
    const snapshot = buildSnapshot(context, areas, devices);
    const [device] = snapshot.devices;
    expect(device).not.toHaveProperty("simModules");
    expect(device?.firmwareVersion).toBe("0.1.0-pilot.13");
    expect(builderStateFromSnapshot(snapshot, context.site.code).areas).toEqual(
      areas,
    );
    expect(
      validBuilder(
        [
          {
            ...areas[0]!,
            telemetries: [
              { ...areas[0]!.telemetries[0]!, sensorRom: "2801000000000000" },
            ],
          },
        ],
        devices,
      ),
    ).toBe(false);
  });
});
