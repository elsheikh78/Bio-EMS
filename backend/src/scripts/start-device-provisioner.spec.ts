import request from "supertest";
import { describe, expect, it, vi } from "vitest";
import { LocalProvisioningRunner } from "../modules/device-provisioning/device-provisioning.runner";
import { createDeviceProvisionerApp } from "./start-device-provisioner";

describe("Direct hardware provisioner", () => {
  const token = "controlled-test-provisioner-token";
  const authorize = "Bearer " + token;

  it("does not offer the retired hardware operations", async () => {
    const runner = new LocalProvisioningRunner({
      applicationRoot: process.cwd(),
      esptoolPath: "test-esptool.exe",
    });
    const app = createDeviceProvisionerApp(runner, token);
    expect((await request(app).get("/sim/health").set("Authorization", authorize)).status).toBe(
      404
    );
    for (const operation of ["flash", "detect", "scan"]) {
      const response = await request(app)
        .post("/sim/" + operation)
        .set("Authorization", authorize)
        .send({ port: "COM7" });
      expect(response.status).toBe(404);
    }
  });

  it("passes the selected connectivity mode to Direct commissioning", async () => {
    const runner = new LocalProvisioningRunner({
      applicationRoot: process.cwd(),
      esptoolPath: "test-esptool.exe",
    });
    const provision = vi.spyOn(runner, "provision").mockRejectedValue(new Error("simulated"));
    const response = await request(createDeviceProvisionerApp(runner, token))
      .post("/provision")
      .set("Authorization", authorize)
      .send({
        port: "COM7",
        networkMode: "ethernet",
        platformUrl: "https://bioems.example",
        pairingCode: "123456789012",
        expectedHardwareUid: "AABBCCDDEEFF",
        expectedFirmwareVersion: "0.1.0-pilot.15",
      });
    expect(response.status).toBe(503);
    expect(provision).toHaveBeenCalledWith(
      "COM7",
      expect.objectContaining({ networkMode: "ethernet" })
    );
  });
});
