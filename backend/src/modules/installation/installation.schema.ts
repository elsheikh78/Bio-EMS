import { z } from "zod";

const code = z
  .string()
  .trim()
  .min(1)
  .max(64)
  .regex(/^[A-Za-z0-9_-]+$/);
const telemetry = z
  .object({
    code,
    name: z.string().trim().min(1).max(200),
    type: z.enum(["TEMPERATURE", "HUMIDITY", "PRESSURE", "CO2", "DOOR", "OTHER"]),
    unit: z.string().trim().min(1).max(32),
    warningLow: z.number().nullable().optional(),
    alarmLow: z.number().nullable().optional(),
    warningHigh: z.number().nullable().optional(),
    alarmHigh: z.number().nullable().optional(),
    warningDelaySeconds: z.number().int().min(0).max(86400).default(0),
    criticalDelaySeconds: z.number().int().min(0).max(86400).default(0),
    calibrationOffset: z.number().default(0),
  })
  .strict();
const area = z
  .object({
    code,
    name: z.string().trim().min(1).max(200),
    description: z.string().trim().max(500).nullable().optional(),
    telemetries: z.array(telemetry).min(1),
  })
  .strict();
const site = z
  .object({
    code,
    name: z.string().trim().min(1).max(200),
    location: z.string().trim().max(300).nullable().optional(),
    timezone: z.string().trim().min(1).max(100),
    areas: z.array(area).min(1),
  })
  .strict();
function validDirectRom(rom: string) {
  if (!/^28[A-F0-9]{14}$/.test(rom)) return false;
  let crc = 0;
  for (let index = 0; index < 14; index += 2) {
    crc ^= Number.parseInt(rom.slice(index, index + 2), 16);
    for (let bit = 0; bit < 8; bit++) {
      crc = (crc >>> 1) ^ (crc & 1 ? 0x8c : 0);
    }
  }
  return crc === Number.parseInt(rom.slice(14), 16);
}

const device = z
  .object({
    deviceId: code,
    siteCode: code,
    type: z.string().trim().min(1).max(100),
    protocol: z.enum(["mqtt", "modbus", "other"]),
    manufacturer: z.string().trim().max(100).nullable().optional(),
    model: z.string().trim().max(100).nullable().optional(),
    firmwareVersion: z.string().trim().max(100).nullable().optional(),
    sensorAcquisition: z.enum(["direct-ds18b20", "rs485-sim-d4"]).optional(),
    // SIM-D4 uses addresses 1..4; each fitted module contributes four channels.
    simModules: z.number().int().min(1).max(4).optional(),
    mappings: z
      .array(
        z
          .object({
            areaCode: code,
            telemetryCode: code,
            channel: z.number().int().min(0).max(1023),
            sensorBus: z.number().int().min(1).max(8).optional(),
            sensorRom: z
              .string()
              .refine(validDirectRom, "Use a valid family-28 DS18B20 ROM with its CRC")
              .optional(),
          })
          .strict()
      )
      .min(1),
  })
  .strict()
  .superRefine((device, ctx) => {
    if (device.sensorAcquisition === "direct-ds18b20") {
      if (
        device.firmwareVersion !== "0.1.0-pilot.13" &&
        device.firmwareVersion !== "0.1.0-pilot.14"
      ) {
        ctx.addIssue({
          code: "custom",
          path: ["firmwareVersion"],
          message: "Direct DS18B20 requires supported Main pilot.13 or pilot.14 firmware",
        });
      }
      if (device.simModules !== undefined) {
        ctx.addIssue({
          code: "custom",
          path: ["simModules"],
          message: "Direct DS18B20 does not use SIM modules",
        });
      }
      const channels = new Set<number>();
      const roms = new Set<string>();
      for (const [index, mapping] of device.mappings.entries()) {
        if (mapping.channel < 1 || mapping.channel > 16 || channels.has(mapping.channel)) {
          ctx.addIssue({
            code: "custom",
            path: ["mappings", index, "channel"],
            message: "Use a unique Direct channel from 1 to 16",
          });
        }
        channels.add(mapping.channel);
        if (mapping.sensorBus === undefined) {
          ctx.addIssue({
            code: "custom",
            path: ["mappings", index, "sensorBus"],
            message: "Select Direct bus 1 to 8",
          });
        }
        if (!mapping.sensorRom || roms.has(mapping.sensorRom)) {
          ctx.addIssue({
            code: "custom",
            path: ["mappings", index, "sensorRom"],
            message: "Enter a unique DS18B20 ROM",
          });
        } else {
          roms.add(mapping.sensorRom);
        }
      }
      return;
    }
    for (const [index, mapping] of device.mappings.entries()) {
      if (mapping.sensorRom !== undefined || mapping.sensorBus !== undefined) {
        ctx.addIssue({
          code: "custom",
          path: ["mappings", index],
          message: "A DS18B20 ROM and bus require the Direct profile",
        });
      }
    }
    if (device.simModules === undefined) return;
    for (const [index, mapping] of device.mappings.entries()) {
      if (mapping.channel < 1 || mapping.channel > device.simModules * 4) {
        ctx.addIssue({
          code: "custom",
          path: ["mappings", index, "channel"],
          message: "SIM-D4 channel must be within fitted modules (1..simModules*4)",
        });
      }
    }
  });

export const installationSnapshotSchema = z
  .object({
    companyName: z.string().trim().min(1).max(200),
    sites: z.array(site).min(1),
    devices: z.array(device).min(1),
  })
  .strict()
  .superRefine((snapshot, ctx) => {
    for (const [deviceIndex, device] of snapshot.devices.entries()) {
      if (device.sensorAcquisition !== "direct-ds18b20") continue;
      const mappedSite = snapshot.sites.find((item) => item.code === device.siteCode);
      for (const [index, mapping] of device.mappings.entries()) {
        const target = mappedSite?.areas
          .find((item) => item.code === mapping.areaCode)
          ?.telemetries.find((item) => item.code === mapping.telemetryCode);
        if (target && (target.type !== "TEMPERATURE" || target.unit !== "°C")) {
          ctx.addIssue({
            code: "custom",
            path: ["devices", deviceIndex, "mappings", index],
            message: "Direct DS18B20 channels measure temperature in °C",
          });
        }
      }
    }
  });

export const createInstallationSchema = z.object({ snapshot: installationSnapshotSchema }).strict();
export const reviseInstallationSchema = z
  .object({
    snapshot: installationSnapshotSchema,
    reason: z.string().trim().min(1).max(1000),
  })
  .strict();
export const installationParamsSchema = z.object({ installationId: z.string().uuid() }).strict();
export const installationListQuerySchema = z
  .object({
    customerId: z
      .string()
      .regex(/^[1-9]\d*$/)
      .optional(),
  })
  .strict();
export const installationReceiptSchema = z
  .object({
    revision: z.number().int().positive(),
    checksum: z.string().regex(/^[a-f0-9]{64}$/),
    deviceIdentity: z.string().trim().min(1).max(128),
  })
  .strict();
export const installationDecisionSchema = z
  .object({
    decision: z.enum(["ACCEPT", "REJECT"]),
    note: z.string().trim().max(1000).nullable().optional(),
  })
  .strict();

export type InstallationSnapshot = z.infer<typeof installationSnapshotSchema>;
