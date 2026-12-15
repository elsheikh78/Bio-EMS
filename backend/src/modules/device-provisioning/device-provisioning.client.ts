import { AppError } from "../../errors/app-error";

type ProvisionerRequest = {
  method?: "GET" | "POST";
  body?: object;
  timeoutMs?: number;
};

function unavailable(message: string) {
  return new AppError(message, 503, "DEVICE_PROVISIONER_UNAVAILABLE");
}

export class DeviceProvisioningLocalClient {
  constructor(private readonly environment: NodeJS.ProcessEnv = process.env) {}

  private settings() {
    const url = this.environment.BIOEMS_PROVISIONER_URL?.trim();
    const token = this.environment.BIOEMS_PROVISIONER_TOKEN?.trim();
    if (!url || !token) throw unavailable("Local device provisioner is not configured");
    if (!/^http:\/\/127\.0\.0\.1:\d+$/.test(url)) {
      throw unavailable("Local device provisioner URL is not loopback-only");
    }
    return { url, token };
  }

  private async request<T>(path: string, input: ProvisionerRequest = {}): Promise<T> {
    const { url, token } = this.settings();
    try {
      const response = await fetch(`${url}${path}`, {
        method: input.method ?? "GET",
        headers: {
          Authorization: `Bearer ${token}`,
          ...(input.body ? { "Content-Type": "application/json" } : {}),
        },
        body: input.body ? JSON.stringify(input.body) : undefined,
        signal: AbortSignal.timeout(input.timeoutMs ?? 15_000),
      });
      const payload = (await response.json()) as unknown;
      if (!response.ok) {
        if (
          response.status === 409 &&
          payload &&
          typeof payload === "object" &&
          "code" in payload &&
          payload.code === "DIRECT_CONTROLLER_REQUIRES_MAINTENANCE"
        ) {
          throw new AppError(
            "No verified unbound Direct ESP32-S3 on this COM port. No configuration was written. Prepare blank boards with Hardware Tester; keep bound or incompatible boards in controlled maintenance.",
            409,
            "DIRECT_CONTROLLER_REQUIRES_MAINTENANCE"
          );
        }
        if (
          path === "/flash" &&
          response.status === 409 &&
          payload &&
          typeof payload === "object" &&
          "code" in payload &&
          payload.code === "DEVICE_FIRMWARE_VERSION_MISMATCH"
        ) {
          throw new AppError(
            "Controlled firmware does not match the installation device target; no flash performed",
            409,
            "DEVICE_FIRMWARE_VERSION_MISMATCH"
          );
        }
        throw unavailable(
          `Local device provisioner rejected the operation with HTTP ${response.status}`
        );
      }
      return payload as T;
    } catch (error) {
      if (error instanceof AppError) throw error;
      const message = error instanceof Error ? error.message : "unknown local provisioner error";
      throw unavailable(`Local device provisioner request failed: ${message}`);
    }
  }

  health() {
    return this.request<{
      status: "UP";
      target: "ESP32-S3";
      esptoolReady: boolean;
      firmwareReady: boolean;
    }>("/health");
  }

  ports() {
    return this.request<{
      ports: Array<{
        port: string;
        name: string | null;
        pnpDeviceId: string | null;
        manufacturer: string | null;
      }>;
    }>("/ports");
  }

  detect(port: string) {
    return this.request<{
      port: string;
      chip: string | null;
      supported: boolean;
      toolOutput: string;
    }>("/detect", { method: "POST", body: { port }, timeoutMs: 30_000 });
  }

  validateTls(platformUrl: string) {
    return this.request<{
      platformOrigin: string;
      hostname: string;
      fingerprint256: string;
      validTo: string;
    }>("/validate-tls", { method: "POST", body: { platformUrl } });
  }

  flash(port: string, expectedFirmwareVersion?: string) {
    return this.request<{
      port: string;
      hardwareUid: string;
      firmwareVersion: string;
      protocolVersion: string;
      bindingSchemaVersion: number;
      toolOutput: string;
    }>("/flash", { method: "POST", body: { port, expectedFirmwareVersion }, timeoutMs: 230_000 });
  }

  provision(
    port: string,
    input: {
      networkMode?: "wifi" | "ethernet" | "auto";
      wifiSsid?: string;
      wifiPassword?: string;
      platformUrl: string;
      pairingCode: string;
      expectedHardwareUid: string;
      expectedFirmwareVersion: string;
    }
  ) {
    return this.request<{
      port: string;
      hardwareUid: string;
      platformBindingId: string;
      configurationRevision: number;
      configurationChecksum: string;
      installationId: string;
      deviceId: string;
      siteCode: string;
      toolOutput: string;
    }>("/provision", {
      method: "POST",
      body: { port, ...input },
      timeoutMs: 120_000,
    });
  }
}

export const deviceProvisioningLocalClient = new DeviceProvisioningLocalClient();
