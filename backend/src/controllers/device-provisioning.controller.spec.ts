import express, { type ErrorRequestHandler } from "express";
import request from "supertest";
import { beforeEach, describe, expect, it, vi } from "vitest";
import { AppError } from "../errors/app-error";

const mocked = vi.hoisted(() => ({
  bindings: vi.fn(),
  issue: vi.fn(),
  validateTls: vi.fn(),
  detect: vi.fn(),
  flash: vi.fn(),
  provision: vi.fn(),
  verified: vi.fn(),
  activate: vi.fn(),
  prepare: vi.fn(),
  recordEvent: vi.fn(),
}));
vi.mock("../../database/sqlite/client", () => ({ sqlite: { prepare: mocked.prepare } }));
vi.mock("../modules/device-pairing/device-pairing.service", () => ({
  devicePairingService: { listBindings: mocked.bindings, issuePairingCode: mocked.issue },
}));
vi.mock("../modules/installation/installation.service", () => ({
  installationService: {
    hasVerifiedProvisioningForRevision: mocked.verified,
    activateProvisionedInstallation: mocked.activate,
  },
}));
vi.mock("../modules/device-provisioning/device-provisioning.client", () => ({
  deviceProvisioningLocalClient: {
    validateTls: mocked.validateTls,
    detect: mocked.detect,
    flash: mocked.flash,
    provision: mocked.provision,
  },
}));
import { flashAndBindInstallationDevice } from "./device-provisioning.controller";

const app = express();
app.use(express.json());
app.post(
  "/flash-bind",
  (req, _res, next) => {
    req.platformPrincipal = { kind: "platform", type: "SYSTEM_OWNER", username: "owner", id: "1" };
    next();
  },
  flashAndBindInstallationDevice
);
const errors: ErrorRequestHandler = (error: unknown, _req, res, _next) => {
  res.status(error instanceof AppError ? error.statusCode : 500).json({
    code: error instanceof AppError ? error.code : "ERROR",
  });
};
app.use(errors);
const installationId = "11111111-1111-4111-8111-111111111111";
const bindingId = "22222222-2222-4222-8222-222222222222";
const hardwareUid = "AABBCCDDEEFF";
const expectedChecksum = "a".repeat(64);
const version = "0.1.0-pilot.15";
const input = {
  installationId,
  deviceId: "D1",
  port: "COM7",
  platformUrl: "https://controller.example",
  networkMode: "ethernet",
};
const binding = {
  deviceId: "D1",
  platformBindingId: bindingId,
  hardwareUid,
  status: "ACTIVE",
  firmwareVersion: version,
};
const deviceReceipt = {
  deviceId: "D1",
  installationId,
  siteCode: "S1",
  platformBindingId: bindingId,
  hardwareUid,
  configurationRevision: 3,
  configurationChecksum: expectedChecksum,
};

describe("Direct Flash & Bind receipts", () => {
  beforeEach(() => {
    vi.resetAllMocks();
    mocked.prepare.mockImplementation((sql: string) => {
      if (sql.includes("FROM platform_installations"))
        return { get: () => ({ id: 1, status: "PENDING_DELIVERY" }) };
      if (sql.includes("FROM platform_installation_revisions"))
        return {
          get: () => ({
            id: 9,
            revision: 3,
            checksum: expectedChecksum,
            snapshotJson: JSON.stringify({
              sites: [{ code: "S1" }],
              devices: [
                {
                  deviceId: "D1",
                  siteCode: "S1",
                  type: "zone-controller",
                  protocol: "mqtt",
                  model: "BIO-EMS-SC-V1",
                  firmwareVersion: version,
                  sensorAcquisition: "direct-ds18b20",
                  mappings: [
                    {
                      areaCode: "A1",
                      telemetryCode: "T1",
                      channel: 1,
                      sensorBus: 1,
                      sensorRom: "2801000000000029",
                    },
                  ],
                },
              ],
            }),
          }),
        };
      if (sql.includes("INSERT INTO platform_installation_events"))
        return { run: mocked.recordEvent };
      throw new Error("Unexpected test SQL");
    });
    mocked.bindings.mockReturnValueOnce([]).mockReturnValue([binding]);
    mocked.detect.mockResolvedValue({ chip: "ESP32-S3", supported: true });
    mocked.flash.mockResolvedValue({ hardwareUid, firmwareVersion: version, port: "COM7" });
    mocked.issue.mockReturnValue({ pairing_code: "123456789012" });
    mocked.provision.mockResolvedValue(deviceReceipt);
    mocked.verified.mockReturnValue(true);
    mocked.activate.mockReturnValue({ status: "CONFIG_ACTIVE" });
  });

  it("never recovers or activates from an ACTIVE database binding alone", async () => {
    mocked.bindings.mockReset().mockReturnValue([binding]);
    const response = await request(app).post("/flash-bind").send(input);
    expect(response.status).toBe(409);
    expect(response.body).toEqual({ code: "ACTIVE_DEVICE_REQUIRES_MAINTENANCE" });
    for (const operation of [
      mocked.detect,
      mocked.flash,
      mocked.provision,
      mocked.issue,
      mocked.activate,
      mocked.recordEvent,
    ]) {
      expect(operation).not.toHaveBeenCalled();
    }
  });

  it("does not issue a pairing code or write any configuration when flash preflight rejects", async () => {
    mocked.flash.mockRejectedValue(
      new AppError("not verified", 409, "DIRECT_CONTROLLER_REQUIRES_MAINTENANCE")
    );
    const response = await request(app).post("/flash-bind").send(input);
    expect(response.status).toBe(409);
    for (const operation of [mocked.provision, mocked.issue, mocked.activate, mocked.recordEvent]) {
      expect(operation).not.toHaveBeenCalled();
    }
  });

  it("rejects a fresh board receipt for a different checksum and does not activate", async () => {
    mocked.provision.mockResolvedValue({ ...deviceReceipt, configurationChecksum: "b".repeat(64) });
    const response = await request(app).post("/flash-bind").send(input);
    expect(response.status).toBe(409);
    expect(mocked.recordEvent.mock.calls.map((args) => args[2])).toEqual([
      "DEVICE_FIRMWARE_FLASHED",
    ]);
    expect(mocked.activate).not.toHaveBeenCalled();
  });

  it("records exact board evidence before completing a new binding", async () => {
    const response = await request(app).post("/flash-bind").send(input);
    expect(response.status).toBe(200);
    expect(response.body).toMatchObject({
      installationStatus: "CONFIG_ACTIVE",
      recoveredExistingBinding: false,
    });
    expect(mocked.provision).toHaveBeenCalledWith(
      "COM7",
      expect.objectContaining({
        expectedHardwareUid: hardwareUid,
        expectedFirmwareVersion: version,
      })
    );
    expect(mocked.recordEvent).toHaveBeenCalledWith(
      1,
      9,
      "DEVICE_PROVISIONING_COMPLETED",
      "owner#1",
      expect.stringMatching(/^\d{4}-\d{2}-\d{2}T/),
      expect.stringMatching(expectedChecksum)
    );
    expect(mocked.verified).toHaveBeenCalledWith(installationId, 9);
  });
});
