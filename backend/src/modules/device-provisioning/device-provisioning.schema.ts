import { z } from "zod";
import { DIRECT_CONTROLLER_FIRMWARE } from "../installation/installation.schema";

export const windowsSerialPortSchema = z
  .string()
  .trim()
  .toUpperCase()
  .regex(/^COM[1-9]\d{0,2}$/);

const wifiSsidSchema = z
  .string()
  .min(1)
  .max(32)
  .refine((value) => !/[\r\n\t ]/.test(value), {
    message: "Pilot Wi-Fi SSID must not contain whitespace",
  });

const wifiPasswordSchema = z
  .string()
  .min(8)
  .max(63)
  .refine((value) => !/[\r\n]/.test(value), {
    message: "Wi-Fi password must not contain line breaks",
  });

const networkFields = {
  networkMode: z.enum(["wifi", "ethernet", "auto"]).default("wifi"),
  wifiSsid: wifiSsidSchema.optional(),
  wifiPassword: wifiPasswordSchema.optional(),
};
const validateNetwork = (
  value: { networkMode: string; wifiSsid?: string; wifiPassword?: string },
  ctx: z.RefinementCtx
) => {
  if (value.networkMode !== "ethernet" && (!value.wifiSsid || !value.wifiPassword))
    ctx.addIssue({ code: "custom", path: ["wifiSsid"], message: "Wi-Fi credentials are required" });
  if (
    value.networkMode === "ethernet" &&
    (value.wifiSsid !== undefined || value.wifiPassword !== undefined)
  )
    ctx.addIssue({ code: "custom", message: "Ethernet does not accept Wi-Fi credentials" });
};

const platformUrlSchema = z
  .string()
  .trim()
  .min(1)
  .max(191)
  .refine(
    (value) => {
      try {
        const url = new URL(value);
        return (
          url.protocol === "https:" &&
          !url.username &&
          !url.password &&
          !url.search &&
          !url.hash &&
          (url.pathname === "/" || url.pathname === "") &&
          !["localhost", "127.0.0.1", "::1"].includes(
            url.hostname.toLowerCase().replace(/^\[|\]$/g, "")
          )
        );
      } catch {
        return false;
      }
    },
    {
      message: "Platform URL must be a LAN-reachable HTTPS origin",
    }
  );

export const deviceProvisioningDetectSchema = z
  .object({
    port: windowsSerialPortSchema,
  })
  .strict();

export const deviceProvisioningFlashSchema = z
  .object({
    installationId: z.string().uuid(),
    deviceId: z.string().trim().min(1).max(80),
    port: windowsSerialPortSchema,
  })
  .strict();

export const deviceProvisioningFlashBindSchema = z
  .object({
    installationId: z.string().uuid(),
    deviceId: z.string().trim().min(1).max(80),
    port: windowsSerialPortSchema,
    ...networkFields,
    platformUrl: platformUrlSchema,
  })
  .strict()
  .superRefine(validateNetwork);

export const localProvisionerFlashSchema = z
  .object({
    port: windowsSerialPortSchema,
    expectedFirmwareVersion: z.string().trim().min(1).max(100).optional(),
  })
  .strict();

export const localProvisionerProvisionSchema = z
  .object({
    port: windowsSerialPortSchema,
    ...networkFields,
    platformUrl: platformUrlSchema,
    pairingCode: z.string().regex(/^\d{12}$/),
    expectedHardwareUid: z.string().regex(/^[A-F0-9]{12,32}$/),
    expectedFirmwareVersion: z.enum(DIRECT_CONTROLLER_FIRMWARE),
  })
  .strict()
  .superRefine(validateNetwork);

export const firmwareManifestSchema = z
  .object({
    schemaVersion: z.literal(1),
    target: z.literal("esp32s3"),
    model: z.literal("BIO-EMS-SC-V1"),
    firmwareVersion: z.enum(DIRECT_CONTROLLER_FIRMWARE),
    protocolVersion: z.string().min(1),
    bindingSchemaVersion: z.literal(1),
    sourceCommit: z.string().regex(/^[a-f0-9]{40}$/),
    buildSystem: z.literal("ESP-IDF 5.5.5"),
    reproducibleBuild: z.literal(true).optional(),
    flash: z
      .object({
        baud: z.number().int().min(115200).max(921600).default(460800),
        mode: z.enum(["dio", "qio", "dout", "qout"]).default("dio"),
        frequency: z
          .string()
          .regex(/^\d+m$/i)
          .default("40m"),
        size: z.string().min(1).default("detect"),
      })
      .strict(),
    segments: z
      .array(
        z
          .object({
            offset: z.string().regex(/^0x[0-9a-f]+$/i),
            file: z.string().min(1),
            sha256: z.string().regex(/^[a-f0-9]{64}$/),
          })
          .strict()
      )
      .min(1),
  })
  .strict()
  .refine((value) => value.firmwareVersion !== "0.1.0-pilot.15" || value.reproducibleBuild, {
    message: "Direct-only pilot.15 requires a reproducible firmware manifest",
  });

export type FirmwareManifest = z.infer<typeof firmwareManifestSchema>;

export const localProvisionerTlsSchema = z.object({ platformUrl: platformUrlSchema }).strict();
