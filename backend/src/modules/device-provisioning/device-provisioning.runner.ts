import { DIRECT_CONTROLLER_FIRMWARE } from "../installation/installation.schema";
import { validateDeviceTlsCertificate } from "./device-tls-certificate";
import { createHash } from "node:crypto";
import { execFile } from "node:child_process";
import { existsSync, readFileSync, realpathSync, statSync } from "node:fs";
import { dirname, isAbsolute, relative, resolve, sep } from "node:path";
import { promisify } from "node:util";
import {
  firmwareManifestSchema,
  windowsSerialPortSchema,
  type FirmwareManifest,
} from "./device-provisioning.schema";

const execFileAsync = promisify(execFile);

type ProcessResult = { stdout: string; stderr: string };
type ProcessExecutor = (
  executable: string,
  args: string[],
  options: { timeout: number; maxBuffer: number; windowsHide: boolean; env?: NodeJS.ProcessEnv }
) => Promise<ProcessResult>;

export class DeviceFirmwareVersionMismatch extends Error {
  override name = "DeviceFirmwareVersionMismatch";

  constructor() {
    super("Controlled firmware does not match the installation device target; no flash performed");
  }
}

export class ControllerNeedsMaintenance extends Error {
  override name = "ControllerNeedsMaintenance";

  constructor() {
    super(
      "No complete status from an unbound Direct ESP32-S3. Check the board and COM port; use the approved Hardware Tester for a blank bench board. No flash or configuration was performed."
    );
  }
}

const consolePortSetup = [
  "$ErrorActionPreference='Stop'",
  "$portName=$env:BIOEMS_SERIAL_PORT",
  "$serial=[System.IO.Ports.SerialPort]::new($portName,115200,[System.IO.Ports.Parity]::None,8,[System.IO.Ports.StopBits]::One)",
  "$serial.NewLine=[Environment]::NewLine",
  "$serial.ReadTimeout=250",
  "$serial.WriteTimeout=3000",
  "function Read-Window([int]$milliseconds) {",
  "  $deadline=[DateTime]::UtcNow.AddMilliseconds($milliseconds)",
  "  $builder=New-Object Text.StringBuilder",
  "  while([DateTime]::UtcNow -lt $deadline) {",
  "    Start-Sleep -Milliseconds 100",
  "    $chunk=$serial.ReadExisting()",
  "    if($chunk){ [void]$builder.Append($chunk) }",
  "  }",
  "  return $builder.ToString()",
  "}",
  "function Read-ControllerStatus {",
  "  for($attempt=0; $attempt -lt 4; $attempt++) {",
  "    $serial.DiscardInBuffer()",
  "    $serial.WriteLine('status')",
  "    $reply=Read-Window 2000",
  "    if($reply -cmatch '(?m)^BIOEMS_STATUS_END\\r?$') { return $reply }",
  "  }",
  "  throw 'No complete solicited controller status'",
  "}",
  "function Get-StatusField([string]$reply,[string]$field) {",
  "  $values=[regex]::Matches($reply,'(?m)^ *'+[regex]::Escape($field)+': *([^\\r\\n]+)\\r?$')",
  "  if ($values.Count -ne 1) { throw ('Invalid controller status: ' + $field) }",
  "  return $values[0].Groups[1].Value.Trim()",
  "}",
];

const assertUnboundInSameSession = [
  "  try {",
  "    $initial=Read-ControllerStatus",
  "    if((Get-StatusField $initial 'model') -cne 'BIO-EMS-SC-V1' -or",
  "       (Get-StatusField $initial 'acquisition') -cne 'direct-ds18b20' -or",
  "       (Get-StatusField $initial 'state') -cne 'PAIRING_MODE' -or",
  "       (Get-StatusField $initial 'firmware') -cne $env:BIOEMS_EXPECTED_FIRMWARE -or",
  "       (Get-StatusField $initial 'hardware-uid').ToUpperInvariant() -cne $env:BIOEMS_EXPECTED_HARDWARE_UID -or",
  "       (Get-StatusField $initial 'protocol') -cne '1.3' -or",
  "       (Get-StatusField $initial 'binding-schema') -cne '1' -or",
  "       $initial -cmatch '(?m)^ *(?:platform-binding-id|installation-id|device-id):') {",
  "      throw 'Controller differs from the verified unbound Direct target'",
  "    }",
  "  } catch { Write-Output 'BIOEMS_PREFLIGHT_BLOCKED'; return }",
];

export interface LocalProvisioningRunnerConfig {
  applicationRoot: string;
  esptoolPath: string;
  firmwareManifestPath?: string;
  tlsCertificatePath?: string;
}

export interface SerialPortInventoryItem {
  port: string;
  name: string | null;
  pnpDeviceId: string | null;
  manufacturer: string | null;
}

export interface SerialProvisioningInput {
  networkMode?: "wifi" | "ethernet" | "auto";
  wifiSsid?: string;
  wifiPassword?: string;
  platformUrl: string;
  pairingCode: string;
  expectedHardwareUid: string;
  expectedFirmwareVersion: string;
}

function normalizedInside(root: string, candidate: string): string {
  const canonicalRoot = realpathSync(root);
  const canonicalCandidate = realpathSync(candidate);
  const rel = relative(canonicalRoot, canonicalCandidate);
  if (rel === "" || (!rel.startsWith(`..${sep}`) && rel !== ".." && !isAbsolute(rel))) {
    return canonicalCandidate;
  }
  throw new Error("Controlled provisioning path escaped the BIO-EMS application root");
}

function sanitizeToolOutput(value: string): string {
  return value.split(/\r?\n/).filter(Boolean).slice(-40).join("\n").slice(0, 8_000);
}

function sha256(path: string): string {
  return createHash("sha256").update(readFileSync(path)).digest("hex");
}

function parsePortInventory(stdout: string): SerialPortInventoryItem[] {
  const trimmed = stdout.trim();
  if (!trimmed) return [];
  const decoded = JSON.parse(trimmed) as unknown;
  const rows = Array.isArray(decoded) ? decoded : [decoded];
  return rows.flatMap((value) => {
    if (!value || typeof value !== "object") return [];
    const row = value as Record<string, unknown>;
    const parsed = windowsSerialPortSchema.safeParse(row.port);
    if (!parsed.success) return [];
    const optional = (key: string) =>
      typeof row[key] === "string" && row[key] ? String(row[key]) : null;
    return [
      {
        port: parsed.data,
        name: optional("name"),
        pnpDeviceId: optional("pnpDeviceId"),
        manufacturer: optional("manufacturer"),
      },
    ];
  });
}

function inferChip(output: string): string | null {
  if (/ESP32-S3/i.test(output)) return "ESP32-S3";
  const match = output.match(/Chip is\s+([^\r\n(]+)/i);
  return match?.[1]?.trim() ?? null;
}

function provisioningField(output: string, label: string, pattern: string): string {
  const expression = new RegExp("^\\s*" + label + ":\\s*(" + pattern + ")\\s*$", "im");
  const match = output.match(expression);
  if (!match?.[1]) throw new Error("Provisioned controller did not report " + label);
  return match[1];
}

function solicitedStatus(output: string): string {
  const markers = [...output.matchAll(/^BIOEMS_STATUS_END\r?$/gm)];
  if (markers.length !== 1 || markers[0].index === undefined)
    throw new ControllerNeedsMaintenance();
  const status = output.slice(0, markers[0].index);
  const header = status.lastIndexOf("BIO-EMS Site Controller");
  if (header < 0) throw new ControllerNeedsMaintenance();
  return status.slice(header);
}

function requireUnboundController(output: string): string {
  try {
    const status = solicitedStatus(output);
    for (const [label, value] of [
      ["model", "BIO-EMS-SC-V1"],
      ["acquisition", "direct-ds18b20"],
      ["state", "PAIRING_MODE"],
      ["protocol", "1.3"],
      ["binding-schema", "1"],
    ]) {
      if (provisioningField(status, label, "[A-Za-z0-9_.-]+") !== value)
        throw new ControllerNeedsMaintenance();
    }
    const firmware = provisioningField(status, "firmware", "[A-Za-z0-9_.-]+");
    if (!DIRECT_CONTROLLER_FIRMWARE.some((version) => version === firmware))
      throw new ControllerNeedsMaintenance();
    if (/^ *(?:platform-binding-id|installation-id|device-id):/m.test(status))
      throw new ControllerNeedsMaintenance();
    return provisioningField(status, "hardware-uid", "[A-Fa-f0-9]{12,32}").toUpperCase();
  } catch {
    throw new ControllerNeedsMaintenance();
  }
}

function redactProvisioningOutput(output: string, secrets: string[]): string {
  let redacted = output;
  for (const secret of secrets) {
    if (secret) redacted = redacted.split(secret).join("[REDACTED]");
  }
  return sanitizeToolOutput(redacted);
}

export class LocalProvisioningRunner {
  private readonly execute: ProcessExecutor;

  constructor(
    private readonly config: LocalProvisioningRunnerConfig,
    executor?: ProcessExecutor
  ) {
    this.execute =
      executor ??
      (async (executable, args, options) => {
        const result = await execFileAsync(executable, args, {
          timeout: options.timeout,
          maxBuffer: options.maxBuffer,
          windowsHide: options.windowsHide,
          env: options.env,
          encoding: "utf8",
        });
        return { stdout: result.stdout, stderr: result.stderr };
      });
  }

  health() {
    const firmwareReady = Boolean(
      this.config.firmwareManifestPath && existsSync(this.config.firmwareManifestPath)
    );
    return {
      status: "UP" as const,
      target: "ESP32-S3" as const,
      esptoolReady: existsSync(this.config.esptoolPath),
      firmwareReady,
    };
  }

  async listPorts(): Promise<SerialPortInventoryItem[]> {
    const script = [
      "Get-CimInstance Win32_SerialPort",
      "Select-Object @{n='port';e={$_.DeviceID}},@{n='name';e={$_.Name}},@{n='pnpDeviceId';e={$_.PNPDeviceID}},@{n='manufacturer';e={$_.Manufacturer}}",
      "ConvertTo-Json -Compress",
    ].join(" | ");

    const result = await this.execute(
      "powershell.exe",
      ["-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", script],
      { timeout: 10_000, maxBuffer: 256_000, windowsHide: true }
    );
    return parsePortInventory(result.stdout);
  }

  async detect(portInput: string) {
    const port = windowsSerialPortSchema.parse(portInput);
    const esptool = normalizedInside(this.config.applicationRoot, this.config.esptoolPath);
    const result = await this.execute(
      esptool,
      [
        "--chip",
        "esp32s3",
        "--port",
        port,
        "--before",
        "default-reset",
        "--after",
        "hard-reset",
        "chip-id",
      ],
      {
        timeout: 20_000,
        maxBuffer: 512_000,
        windowsHide: true,
        env: { ...process.env, NO_COLOR: "1" },
      }
    );
    const output = `${result.stdout}\n${result.stderr}`;
    const chip = inferChip(output);
    return {
      port,
      chip,
      supported: chip === "ESP32-S3",
      toolOutput: sanitizeToolOutput(output),
    };
  }

  async flash(portInput: string, expectedFirmwareVersion?: string) {
    const port = windowsSerialPortSchema.parse(portInput);
    const manifestPath = this.config.firmwareManifestPath;
    if (!manifestPath || !existsSync(manifestPath)) {
      throw new Error("Controlled BIO-EMS firmware package is not installed");
    }

    const esptool = normalizedInside(this.config.applicationRoot, this.config.esptoolPath);
    const manifestFile = normalizedInside(this.config.applicationRoot, manifestPath);
    const manifest = firmwareManifestSchema.parse(
      JSON.parse(readFileSync(manifestFile, "utf8"))
    ) as FirmwareManifest;
    if (expectedFirmwareVersion && manifest.firmwareVersion !== expectedFirmwareVersion) {
      throw new DeviceFirmwareVersionMismatch();
    }
    const firmwareRoot = dirname(manifestFile);

    const segmentArgs: string[] = [];
    const layout = [
      { offset: "0x0", maxBytes: 0x8000 },
      { offset: "0x8000", maxBytes: 0x1000 },
      { offset: "0x10000", maxBytes: 0x3f0000 },
    ];
    if (manifest.flash.size !== "4MB" || manifest.segments.length !== layout.length)
      throw new Error("Unexpected controller flash layout; no flash performed");
    for (const [index, segment] of manifest.segments.entries()) {
      const expected = layout[index]!;
      if (segment.offset !== expected.offset)
        throw new Error("Unexpected controller flash offset; no flash performed");
      if (isAbsolute(segment.file) || segment.file.includes("..")) {
        throw new Error("Firmware manifest contains an unsafe segment path");
      }
      const path = normalizedInside(
        this.config.applicationRoot,
        resolve(firmwareRoot, segment.file)
      );
      const file = statSync(path);
      if (!file.isFile() || file.size < 1 || file.size > expected.maxBytes)
        throw new Error("Firmware segment exceeds approved partition size; no flash performed");
      if (sha256(path) !== segment.sha256) {
        throw new Error(`Firmware segment checksum mismatch: ${segment.file}`);
      }
      segmentArgs.push(segment.offset, path);
    }

    const hardwareUid = await this.readUnboundController(port);
    const args = [
      "--chip",
      "esp32s3",
      "--port",
      port,
      "--baud",
      String(manifest.flash.baud),
      "--before",
      "default-reset",
      "--after",
      "hard-reset",
      "write-flash",
      "--flash-mode",
      manifest.flash.mode,
      "--flash-freq",
      manifest.flash.frequency,
      "--flash-size",
      manifest.flash.size,
      ...segmentArgs,
    ];
    const result = await this.execute(esptool, args, {
      timeout: 180_000,
      maxBuffer: 2_000_000,
      windowsHide: true,
      env: { ...process.env, NO_COLOR: "1" },
    });
    return {
      port,
      hardwareUid,
      firmwareVersion: manifest.firmwareVersion,
      protocolVersion: manifest.protocolVersion,
      bindingSchemaVersion: manifest.bindingSchemaVersion,
      toolOutput: sanitizeToolOutput(`${result.stdout}\n${result.stderr}`),
    };
  }

  private async readUnboundController(port: string) {
    const script = [
      ...consolePortSetup,
      "$serial.Open()",
      "try { Write-Output (Read-ControllerStatus) }",
      "finally { if($serial.IsOpen){ $serial.Close() }; $serial.Dispose() }",
    ].join("\n");
    try {
      const { stdout } = await this.execute(
        "powershell.exe",
        ["-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", script],
        {
          timeout: 23_000,
          maxBuffer: 64_000,
          windowsHide: true,
          env: { ...process.env, BIOEMS_SERIAL_PORT: port },
        }
      );
      return requireUnboundController(stdout);
    } catch {
      throw new ControllerNeedsMaintenance();
    }
  }

  private readTlsCertificate(platformUrl: string) {
    const certificatePath = this.config.tlsCertificatePath;
    if (!certificatePath || !existsSync(certificatePath))
      throw new Error("BIO-EMS TLS certificate is not installed for device provisioning");
    const certificate = readFileSync(certificatePath);
    if (certificate[0] !== 0x30)
      throw new Error("Device TLS requires the exported DER certificate");
    const identity = validateDeviceTlsCertificate(certificate, platformUrl);
    return { certificate, identity };
  }

  validateTls(platformUrl: string) {
    return this.readTlsCertificate(platformUrl).identity;
  }

  async provision(portInput: string, input: SerialProvisioningInput) {
    const port = windowsSerialPortSchema.parse(portInput);
    const { certificate, identity: tlsIdentity } = this.readTlsCertificate(input.platformUrl);
    const script = [
      ...consolePortSetup,
      "$ssid=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($env:BIOEMS_WIFI_SSID_B64))",
      "$password=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($env:BIOEMS_WIFI_PASSWORD_B64))",
      "$platformUrl=[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($env:BIOEMS_PLATFORM_URL_B64))",
      "$pairingCode=$env:BIOEMS_PAIRING_CODE",
      "$certificate=$env:BIOEMS_CA_DER_B64",
      "$serial.Open()",
      "try {",
      ...assertUnboundInSameSession,
      "  $serial.WriteLine('cabegin')",
      "  if((Read-Window 300) -notmatch 'certificate transfer started') { throw 'Certificate transfer not acknowledged' }",
      "  for($offset=0; $offset -lt $certificate.Length; $offset+=160) {",
      "    $size=[Math]::Min(160,$certificate.Length-$offset)",
      "    $serial.WriteLine('cachunk ' + $certificate.Substring($offset,$size))",
      "    if((Read-Window 300) -notmatch 'certificate chunk saved') { throw 'Certificate chunk rejected' }",
      "  }",
      "  $serial.WriteLine('caend')",
      "  if((Read-Window 750) -notmatch 'platform certificate saved') { throw 'Certificate was not saved' }",
      "  $epoch=[DateTimeOffset]::UtcNow.ToUnixTimeSeconds()",
      "  $serial.WriteLine(('settime {0}' -f $epoch))",
      "  if((Read-Window 500) -notmatch 'UTC time saved') { throw 'Controller UTC time was not saved' }",
      "  if ($env:BIOEMS_NETWORK_MODE -ne 'ethernet') {",
      "  $serial.WriteLine(('setwifi {0} {1}' -f $ssid,$password))",
      "  $wifi=Read-Window 2500",
      "  Write-Output $wifi",
      "  if($wifi -notmatch 'wifi configuration saved') { throw 'Wi-Fi configuration was not acknowledged' }",
      "  }",
      "  $serial.WriteLine('setnetwork ' + $env:BIOEMS_NETWORK_MODE)",
      "  if((Read-Window 750) -notmatch 'network configuration saved') { throw 'Network mode was not acknowledged' }",
      "  $serial.WriteLine(('setplatform {0}' -f $platformUrl))",
      "  $platform=Read-Window 2000",
      "  Write-Output $platform",
      "  if($platform -notmatch 'platform url saved') { throw 'Platform URL was not acknowledged' }",
      "  $serial.WriteLine(('pair {0}' -f $pairingCode))",
      "  $pairing=Read-Window 60000",
      "  Write-Output $pairing",
      "  if($pairing -notmatch 'pairing successful') { throw 'Controller pairing did not complete successfully' }",
      "  $final=Read-ControllerStatus",
      "  if((Get-StatusField $final 'state') -cne 'PAIRED') { throw 'Controller did not enter PAIRED state' }",
      "  Write-Output $final",
      "}",
      "finally { if($serial.IsOpen){ $serial.Close() }; $serial.Dispose() }",
    ].join("\n");

    const result = await this.execute(
      "powershell.exe",
      ["-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-Command", script],
      {
        timeout: 108_000,
        maxBuffer: 1_000_000,
        windowsHide: true,
        env: {
          ...process.env,
          BIOEMS_SERIAL_PORT: port,
          BIOEMS_NETWORK_MODE: input.networkMode ?? "wifi",
          BIOEMS_WIFI_SSID_B64: Buffer.from(input.wifiSsid ?? "", "utf8").toString("base64"),
          BIOEMS_WIFI_PASSWORD_B64: Buffer.from(input.wifiPassword ?? "", "utf8").toString(
            "base64"
          ),
          BIOEMS_PLATFORM_URL_B64: Buffer.from(tlsIdentity.platformOrigin, "utf8").toString(
            "base64"
          ),
          BIOEMS_PAIRING_CODE: input.pairingCode,
          BIOEMS_EXPECTED_HARDWARE_UID: input.expectedHardwareUid,
          BIOEMS_EXPECTED_FIRMWARE: input.expectedFirmwareVersion,
          BIOEMS_CA_DER_B64: certificate.toString("base64"),
        },
      }
    );
    const output = `${result.stdout}\n${result.stderr}`;
    if (/^BIOEMS_PREFLIGHT_BLOCKED\r?$/m.test(result.stdout))
      throw new ControllerNeedsMaintenance();
    const final = solicitedStatus(result.stdout);
    const hardwareUid = provisioningField(
      final,
      "hardware-uid",
      "[A-Fa-f0-9]{12,32}"
    ).toUpperCase();
    if (
      hardwareUid !== input.expectedHardwareUid ||
      provisioningField(final, "firmware", "[A-Za-z0-9_.-]+") !== input.expectedFirmwareVersion ||
      provisioningField(final, "state", "PAIRED") !== "PAIRED"
    ) {
      throw new Error("Verified controller identity changed during provisioning");
    }
    return {
      port,
      hardwareUid,
      configurationRevision: Number(
        provisioningField(final, "configuration-revision", "[1-9][0-9]{0,9}")
      ),
      configurationChecksum: provisioningField(
        final,
        "configuration-checksum",
        "[a-fA-F0-9]{64}"
      ).toLowerCase(),
      platformBindingId: provisioningField(
        final,
        "platform-binding-id",
        "[0-9a-fA-F-]{36}"
      ).toLowerCase(),
      installationId: provisioningField(final, "installation-id", "[0-9a-fA-F-]{36}").toLowerCase(),
      deviceId: provisioningField(final, "device-id", "[A-Za-z0-9_-]{1,80}"),
      siteCode: provisioningField(final, "site-code", "[A-Za-z0-9_-]{1,80}"),
      toolOutput: redactProvisioningOutput(output, [input.wifiPassword ?? "", input.pairingCode]),
    };
  }
}
