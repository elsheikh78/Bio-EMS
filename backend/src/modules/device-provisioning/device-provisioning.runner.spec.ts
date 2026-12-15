import { createHash, X509Certificate } from "node:crypto";
import { mkdtempSync, mkdirSync, rmSync, writeFileSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, describe, expect, it } from "vitest";
import { LocalProvisioningRunner } from "./device-provisioning.runner";

type Invocation = { executable: string; args: string[] };

describe("LocalProvisioningRunner", () => {
  const directories: string[] = [];

  afterEach(() => {
    for (const directory of directories.splice(0)) {
      rmSync(directory, { recursive: true, force: true });
    }
  });

  function workspace() {
    const root = mkdtempSync(join(tmpdir(), "bioems-provisioner-"));
    directories.push(root);
    const runtime = join(root, "runtime", "esptool");
    const firmware = join(root, "firmware", "site-controller");
    mkdirSync(runtime, { recursive: true });
    mkdirSync(firmware, { recursive: true });
    const esptoolPath = join(runtime, "esptool.exe");
    writeFileSync(esptoolPath, "controlled-test-tool");
    const tlsCertificatePath = join(root, "bioems-local.cer");
    writeFileSync(
      tlsCertificatePath,
      new X509Certificate(
        readFileSync(join(process.cwd(), "src/modules/device-provisioning/test-fixtures/valid.pem"))
      ).raw
    );
    return { root, firmware, esptoolPath, tlsCertificatePath };
  }

  it("enumerates only validated Windows COM ports using a fixed PowerShell query", async () => {
    const { root, esptoolPath } = workspace();
    const calls: Invocation[] = [];
    const runner = new LocalProvisioningRunner(
      { applicationRoot: root, esptoolPath },
      async (executable, args) => {
        calls.push({ executable, args });
        return {
          stdout: JSON.stringify([
            {
              port: "COM7",
              name: "USB Serial Device (COM7)",
              pnpDeviceId: "USB\\VID_303A&PID_1001",
              manufacturer: "Espressif",
            },
            { port: "LPT1", name: "not serial" },
          ]),
          stderr: "",
        };
      }
    );

    await expect(runner.listPorts()).resolves.toEqual([
      {
        port: "COM7",
        name: "USB Serial Device (COM7)",
        pnpDeviceId: "USB\\VID_303A&PID_1001",
        manufacturer: "Espressif",
      },
    ]);
    expect(calls).toHaveLength(1);
    expect(calls[0].executable).toBe("powershell.exe");
    expect(calls[0].args.join(" ")).toContain("Win32_SerialPort");
  });

  it("detects an ESP32-S3 only through the controlled esptool path", async () => {
    const { root, esptoolPath } = workspace();
    const calls: Invocation[] = [];
    const runner = new LocalProvisioningRunner(
      { applicationRoot: root, esptoolPath },
      async (executable, args) => {
        calls.push({ executable, args });
        return {
          stdout: "esptool v5.4.0\nChip is ESP32-S3 (QFN56)\n",
          stderr: "",
        };
      }
    );

    await expect(runner.detect("com12")).resolves.toMatchObject({
      port: "COM12",
      chip: "ESP32-S3",
      supported: true,
    });
    expect(calls[0].executable).toBe(esptoolPath);
    expect(calls[0].args).toEqual([
      "--chip",
      "esp32s3",
      "--port",
      "COM12",
      "--before",
      "default-reset",
      "--after",
      "hard-reset",
      "chip-id",
    ]);
  });

  it("rejects unsafe serial-port input before invoking a tool", async () => {
    const { root, esptoolPath } = workspace();
    let invoked = false;
    const runner = new LocalProvisioningRunner({ applicationRoot: root, esptoolPath }, async () => {
      invoked = true;
      return { stdout: "", stderr: "" };
    });

    await expect(runner.detect("COM4 & calc.exe")).rejects.toThrow();
    expect(invoked).toBe(false);
  });

  it("verifies every firmware segment checksum and invokes a fixed write-flash command", async () => {
    const { root, firmware, esptoolPath } = workspace();
    const bootloader = Buffer.from("bootloader");
    const partition = Buffer.from("partition");
    const app = Buffer.from("application");
    writeFileSync(join(firmware, "bootloader.bin"), bootloader);
    writeFileSync(join(firmware, "partition-table.bin"), partition);
    writeFileSync(join(firmware, "bioems-site-controller.bin"), app);
    const digest = (value: Buffer) => createHash("sha256").update(value).digest("hex");
    const manifestPath = join(firmware, "manifest.json");
    writeFileSync(
      manifestPath,
      JSON.stringify({
        schemaVersion: 1,
        target: "esp32s3",
        model: "BIO-EMS-SC-V1",
        firmwareVersion: "0.1.0-pilot.15",
        protocolVersion: "1.3",
        bindingSchemaVersion: 1,
        sourceCommit: "a".repeat(40),
        buildSystem: "ESP-IDF 5.5.5",
        reproducibleBuild: true,
        flash: {
          baud: 460800,
          mode: "dio",
          frequency: "40m",
          size: "detect",
        },
        segments: [
          { offset: "0x0", file: "bootloader.bin", sha256: digest(bootloader) },
          { offset: "0x8000", file: "partition-table.bin", sha256: digest(partition) },
          { offset: "0x10000", file: "bioems-site-controller.bin", sha256: digest(app) },
        ],
      })
    );

    const calls: Invocation[] = [];
    const runner = new LocalProvisioningRunner(
      { applicationRoot: root, esptoolPath, firmwareManifestPath: manifestPath },
      async (executable, args) => {
        calls.push({ executable, args });
        return { stdout: "Hash of data verified.\nHard resetting via RTS pin...", stderr: "" };
      }
    );

    await expect(runner.flash("COM8", "0.1.0-pilot.13")).rejects.toThrow("no flash performed");
    expect(calls).toHaveLength(0);
    await expect(runner.flash("COM8", "0.1.0-pilot.15")).resolves.toMatchObject({
      port: "COM8",
      firmwareVersion: "0.1.0-pilot.15",
      protocolVersion: "1.3",
      bindingSchemaVersion: 1,
    });
    expect(calls[0].executable).toBe(esptoolPath);
    expect(calls[0].args).toContain("write-flash");
    expect(calls[0].args).toContain("0x10000");
    expect(calls[0].args.some((value) => value.endsWith("bioems-site-controller.bin"))).toBe(true);
  });

  it("fails closed when a firmware segment checksum does not match", async () => {
    const { root, firmware, esptoolPath } = workspace();
    writeFileSync(join(firmware, "app.bin"), "tampered");
    const manifestPath = join(firmware, "manifest.json");
    writeFileSync(
      manifestPath,
      JSON.stringify({
        schemaVersion: 1,
        target: "esp32s3",
        model: "BIO-EMS-SC-V1",
        firmwareVersion: "0.1.0-pilot.15",
        protocolVersion: "1.3",
        bindingSchemaVersion: 1,
        sourceCommit: "a".repeat(40),
        buildSystem: "ESP-IDF 5.5.5",
        reproducibleBuild: true,
        flash: { baud: 460800, mode: "dio", frequency: "40m", size: "detect" },
        segments: [{ offset: "0x10000", file: "app.bin", sha256: "a".repeat(64) }],
      })
    );

    let invoked = false;
    const runner = new LocalProvisioningRunner(
      { applicationRoot: root, esptoolPath, firmwareManifestPath: manifestPath },
      async () => {
        invoked = true;
        return { stdout: "", stderr: "" };
      }
    );

    await expect(runner.flash("COM9")).rejects.toThrow("checksum mismatch");
    expect(invoked).toBe(false);
  });

  it("provisions over the fixed serial helper without exposing bootstrap secrets in arguments or evidence", async () => {
    const { root, esptoolPath, tlsCertificatePath } = workspace();
    let captured:
      { executable: string; args: string[]; env: NodeJS.ProcessEnv | undefined } | undefined;
    const runner = new LocalProvisioningRunner(
      { applicationRoot: root, esptoolPath, tlsCertificatePath },
      async (executable, args, options) => {
        captured = { executable, args, env: options.env };
        return {
          stdout: [
            "hardware-uid: AABBCCDDEEFF",
            "wifi configuration saved secret-pass",
            "platform url saved",
            "pairing successful 123456789012",
            "state: PAIRED",
            "platform-binding-id: 11111111-1111-4111-8111-111111111111",
            "installation-id: 22222222-2222-4222-8222-222222222222",
            "device-id: D001",
            "site-code: SITE1",
          ].join("\n"),
          stderr: "",
        };
      }
    );

    const result = await runner.provision("com7", {
      wifiSsid: "PilotNet",
      wifiPassword: "secret-pass",
      platformUrl: "https://192.168.1.20",
      pairingCode: "123456789012",
    });

    expect(captured?.executable).toBe("powershell.exe");
    expect(captured?.args.join(" ")).not.toContain("secret-pass");
    expect(captured?.args.join(" ")).not.toContain("123456789012");
    expect(captured?.env?.BIOEMS_PAIRING_CODE).toBe("123456789012");
    expect(result).toMatchObject({
      port: "COM7",
      hardwareUid: "AABBCCDDEEFF",
      platformBindingId: "11111111-1111-4111-8111-111111111111",
      installationId: "22222222-2222-4222-8222-222222222222",
      deviceId: "D001",
      siteCode: "SITE1",
    });
    expect(result.toolOutput).not.toContain("secret-pass");
    expect(result.toolOutput).not.toContain("123456789012");
  });
});

describe("TLS preflight before serial side effects", () => {
  it("does not start a serial process when the URL does not match the controlled certificate", async () => {
    const directory = mkdtempSync(join(tmpdir(), "bioems-tls-preflight-"));
    try {
      const path = join(directory, "public.cer");
      writeFileSync(
        path,
        new X509Certificate(
          readFileSync(
            join(process.cwd(), "src/modules/device-provisioning/test-fixtures/valid.pem")
          )
        ).raw
      );
      let invoked = false;
      const runner = new LocalProvisioningRunner(
        { applicationRoot: directory, esptoolPath: "unused", tlsCertificatePath: path },
        async () => {
          invoked = true;
          return { stdout: "", stderr: "" };
        }
      );
      await expect(
        runner.provision("COM7", {
          platformUrl: "https://192.168.1.21",
          pairingCode: "123456789012",
          wifiSsid: "test",
          wifiPassword: "not-sent",
        })
      ).rejects.toThrow(/SAN/);
      expect(invoked).toBe(false);
    } finally {
      rmSync(directory, { recursive: true, force: true });
    }
  });
});
