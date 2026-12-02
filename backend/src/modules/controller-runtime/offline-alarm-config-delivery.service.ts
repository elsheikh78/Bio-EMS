import { createHash } from "node:crypto";
import type Database from "better-sqlite3";
import { sqlite } from "../../../database/sqlite/client";
import { createConfigDeliveryEnvelope } from "../controller-sync/offline-critical-config.contract";

interface BindingSiteRow {
  device_identity: string;
  site_code: string;
  site_id: number;
  site_uuid: string;
  site_active: number;
  device_status: string;
  device_activated: number;
}

interface SensorRow {
  sensor_uuid: string;
  device_id: string;
  channel: number;
  warning_low: number | null;
  alarm_low: number | null;
  warning_high: number | null;
  alarm_high: number | null;
  warning_delay_seconds: number;
  critical_delay_seconds: number;
}

interface RecipientRow {
  recipient_uuid: string;
  sms_address: string;
  eligible_severities_json: string;
}

interface CriticalStepRow {
  policy_id: number;
  position: number;
  delay_seconds: number;
  recipient_uuid: string;
}

export interface OfflineAlarmConfigChunk {
  available: boolean;
  reason?: string;
  config_version?: number;
  checksum_sha256?: string;
  total_bytes?: number;
  offset: number;
  data: string;
  done: boolean;
}

export class OfflineAlarmConfigDeliveryService {
  constructor(
    private readonly db: Database.Database = sqlite,
    private readonly chunkSize = 700
  ) {
    if (!Number.isInteger(chunkSize) || chunkSize < 128 || chunkSize > 900)
      throw new RangeError("Offline alarm config chunk size must be between 128 and 900 bytes");
  }

  getChunk(bindingId: string, offset: number, now = new Date()): OfflineAlarmConfigChunk {
    if (!Number.isSafeInteger(offset) || offset < 0)
      throw new TypeError("Configuration chunk offset must be a nonnegative integer");
    const built = this.getOrCreateBundle(bindingId, now);
    if (!built)
      return { available: false, reason: "CONFIGURATION_NOT_READY", offset, data: "", done: true };
    const totalBytes = Buffer.byteLength(built.bundleJson, "utf8");
    if (offset > totalBytes)
      throw new RangeError("Configuration chunk offset exceeds bundle length");
    const bytes = Buffer.from(built.bundleJson, "utf8");
    if (offset < totalBytes && (bytes[offset] & 0xc0) === 0x80)
      throw new RangeError("Configuration chunk offset must align to a UTF-8 character boundary");
    let end = Math.min(offset + this.chunkSize, totalBytes);
    while (end < totalBytes && (bytes[end] & 0xc0) === 0x80) end--;
    const data = bytes.subarray(offset, end).toString("utf8");
    return {
      available: true,
      config_version: built.configVersion,
      checksum_sha256: built.checksum,
      total_bytes: totalBytes,
      offset,
      data,
      done: end === totalBytes,
    };
  }

  private getOrCreateBundle(
    bindingId: string,
    now: Date
  ): { configVersion: number; checksum: string; bundleJson: string } | null {
    const binding = this.db
      .prepare(
        `
      SELECT b.device_identity,b.site_code,d.site_id,s.uuid AS site_uuid,
        s.active AS site_active,d.status AS device_status,d.activated AS device_activated
      FROM device_platform_bindings b
      JOIN devices d ON d.device_id=b.device_identity
      JOIN sites s ON s.id=d.site_id AND s.code=b.site_code
      WHERE b.platform_binding_id=? AND b.status='ACTIVE'
    `
      )
      .get(bindingId) as BindingSiteRow | undefined;
    if (!binding?.site_uuid) return null;

    const siteOperational =
      binding.site_active === 1 &&
      binding.device_status === "active" &&
      binding.device_activated === 1;
    const rawSensors = siteOperational
      ? (this.db
          .prepare(
            `
      SELECT sensors.uuid AS sensor_uuid,devices.device_id AS device_id,sensors.channel,
        sensors.warning_low,sensors.alarm_low,sensors.warning_high,sensors.alarm_high,
        sensors.warning_delay_seconds,sensors.critical_delay_seconds
      FROM sensors JOIN devices ON devices.id=sensors.device_id
      WHERE devices.device_id=? AND devices.site_id=?
        AND sensors.enabled=1 AND sensors.channel BETWEEN 1 AND 16
        AND (sensors.alarm_low IS NOT NULL OR sensors.alarm_high IS NOT NULL OR
             sensors.warning_low IS NOT NULL OR sensors.warning_high IS NOT NULL)
      ORDER BY sensors.channel
    `
          )
          .all(binding.device_identity, binding.site_id) as SensorRow[])
      : [];
    const sensors = rawSensors.length <= 16 ? rawSensors : [];

    const recipients =
      siteOperational && sensors.length > 0
        ? (this.db
            .prepare(
              `
      SELECT r.uuid AS recipient_uuid,e.address AS sms_address,
        e.eligible_severities_json
      FROM notification_recipients r
      JOIN notification_recipient_endpoints e ON e.recipient_id=r.id
      WHERE r.site_id=? AND r.status='active' AND e.channel='SMS'
      ORDER BY r.id
    `
            )
            .all(binding.site_id) as RecipientRow[])
        : [];
    const recipientsWithinLimit = recipients.length <= 20;
    const smsTargets = !recipientsWithinLimit
      ? []
      : recipients
          .map((recipient) => {
            let eligible: unknown;
            try {
              eligible = JSON.parse(recipient.eligible_severities_json);
            } catch {
              eligible = [];
            }
            const eligibleSeverities = Array.isArray(eligible)
              ? [
                  ...new Set(
                    eligible.filter(
                      (value): value is "WARNING" | "CRITICAL" =>
                        value === "WARNING" || value === "CRITICAL"
                    )
                  ),
                ]
              : [];
            return {
              recipient_uuid: recipient.recipient_uuid,
              sms_address: recipient.sms_address,
              eligible_severities: eligibleSeverities,
            };
          })
          .filter(
            (target) =>
              /^\+[1-9]\d{7,14}$/.test(target.sms_address) && target.eligible_severities.length > 0
          );

    const targetIds = new Set(smsTargets.map((target) => target.recipient_uuid));
    const rawSteps =
      recipientsWithinLimit && sensors.length > 0
        ? (this.db
            .prepare(
              `
      SELECT p.id AS policy_id,st.position,st.delay_seconds,r.uuid AS recipient_uuid
      FROM escalation_policies p
      JOIN escalation_policy_steps st ON st.policy_id=p.id
      JOIN notification_recipients r ON r.site_id=p.site_id
        AND r.role=st.recipient_role AND r.status='active'
      JOIN notification_recipient_endpoints e ON e.recipient_id=r.id AND e.channel='SMS'
      WHERE p.site_id=? AND p.status='active'
        AND EXISTS (SELECT 1 FROM json_each(p.eligible_severities_json) WHERE value='CRITICAL')
        AND EXISTS (SELECT 1 FROM json_each(st.channels_json) WHERE value='SMS')
        AND EXISTS (SELECT 1 FROM json_each(e.eligible_severities_json) WHERE value='CRITICAL')
      ORDER BY st.delay_seconds,p.id,st.position,r.id
    `
            )
            .all(binding.site_id) as CriticalStepRow[])
        : [];
    const uniqueSteps = new Map<string, CriticalStepRow>();
    for (const step of rawSteps) {
      if (!targetIds.has(step.recipient_uuid)) continue;
      uniqueSteps.set(`${step.delay_seconds}:${step.recipient_uuid}`, step);
    }
    const orderedSteps = [...uniqueSteps.values()].sort(
      (left, right) =>
        left.delay_seconds - right.delay_seconds ||
        left.policy_id - right.policy_id ||
        left.position - right.position ||
        left.recipient_uuid.localeCompare(right.recipient_uuid)
    );
    const criticalSteps =
      sensors.length === 0 || orderedSteps.length > 20
        ? []
        : orderedSteps.map((step, index) => ({
            position: index + 1,
            delay_seconds: step.delay_seconds,
            recipient_uuid: step.recipient_uuid,
          }));

    const base = {
      contract_version: 1 as const,
      site_uuid: binding.site_uuid,
      device_id: binding.device_identity,
      issued_at: now.toISOString(),
      sensors: sensors.map((sensor) => ({
        sensor_uuid: sensor.sensor_uuid,
        device_id: sensor.device_id,
        channel: sensor.channel,
        enabled: true as const,
        warning_low: sensor.warning_low,
        alarm_low: sensor.alarm_low,
        warning_high: sensor.warning_high,
        alarm_high: sensor.alarm_high,
        warning_delay_seconds: sensor.warning_delay_seconds,
        critical_delay_seconds: sensor.critical_delay_seconds,
      })),
      sms_failover: {
        enabled:
          sensors.length > 0 &&
          (sensors.some((sensor) => sensor.warning_low != null || sensor.warning_high != null) ||
            sensors.some((sensor) => sensor.alarm_low != null || sensor.alarm_high != null)) &&
          sensors.every(
            (sensor) =>
              (sensor.warning_low == null && sensor.warning_high == null) ||
              smsTargets.some((target) => target.eligible_severities.includes("WARNING"))
          ) &&
          sensors.every(
            (sensor) =>
              (sensor.alarm_low == null && sensor.alarm_high == null) || criticalSteps.length > 0
          ),
        primary_unavailable_after_seconds: 300,
      },
      sms_targets: smsTargets,
      critical_escalation_steps: criticalSteps,
    };
    const contentHash = createHash("sha256")
      .update(
        JSON.stringify({
          site_uuid: base.site_uuid,
          sensors: base.sensors,
          sms_failover: base.sms_failover,
          sms_targets: base.sms_targets,
          critical_escalation_steps: base.critical_escalation_steps,
        })
      )
      .digest("hex");

    return this.db.transaction(() => {
      const current = this.db
        .prepare(
          `
        SELECT r.config_version,r.content_hash,r.checksum_sha256,r.bundle_json
        FROM offline_alarm_config_current c
        JOIN offline_alarm_config_revisions r ON r.id=c.revision_id
        WHERE c.device_identity=?
      `
        )
        .get(binding.device_identity) as
        | {
            config_version: number;
            content_hash: string;
            checksum_sha256: string;
            bundle_json: string;
          }
        | undefined;
      if (current?.content_hash === contentHash) {
        return {
          configVersion: current.config_version,
          checksum: current.checksum_sha256,
          bundleJson: current.bundle_json,
        };
      }
      const configVersion = (current?.config_version ?? 0) + 1;
      const envelope = createConfigDeliveryEnvelope({ ...base, config_version: configVersion });
      const bundleJson = JSON.stringify(envelope.bundle);
      const inserted = this.db
        .prepare(
          `
        INSERT INTO offline_alarm_config_revisions
          (site_id,device_identity,config_version,content_hash,checksum_sha256,bundle_json,created_at)
        VALUES(?,?,?,?,?,?,?)
      `
        )
        .run(
          binding.site_id,
          binding.device_identity,
          configVersion,
          contentHash,
          envelope.checksum_sha256,
          bundleJson,
          now.toISOString()
        );
      this.db
        .prepare(
          `
        INSERT INTO offline_alarm_config_current(device_identity,site_id,revision_id,updated_at)
        VALUES(?,?,?,?)
        ON CONFLICT(device_identity) DO UPDATE SET
          site_id=excluded.site_id,revision_id=excluded.revision_id,updated_at=excluded.updated_at
      `
        )
        .run(
          binding.device_identity,
          binding.site_id,
          Number(inserted.lastInsertRowid),
          now.toISOString()
        );
      return { configVersion, checksum: envelope.checksum_sha256, bundleJson };
    })();
  }
}
