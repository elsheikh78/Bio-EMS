import type Database from "better-sqlite3";
import { sqlite } from "../../../database/sqlite/client";
import { EscalationPolicyRepository } from "../../repositories/escalation-policy.repository";
import { NotificationRecipientRepository } from "../../repositories/notification-recipient.repository";
import { NotificationDeliveryRepository } from "./notification-delivery.repository";
import { NotificationEventRepository } from "./notification-event.repository";

interface AlarmContext {
  status: string;
  severity: "WARNING" | "CRITICAL";
  siteId: number;
}

export class NotificationEscalationOrchestrator {
  constructor(
    private readonly database: Database.Database = sqlite,
    private readonly events = new NotificationEventRepository(database),
    private readonly deliveries = new NotificationDeliveryRepository(database),
    private readonly policies = new EscalationPolicyRepository(database),
    private readonly recipients = new NotificationRecipientRepository(database)
  ) {}

  tick(now = new Date()): number {
    let created = 0;
    for (const event of this.events.listPending(100)) {
      if (event.sourceType === "DEVICE") {
        if (typeof event.payload.systemHealthId === "number") {
          created += this.escalateHealth(
            event.payload.systemHealthId,
            event.id,
            event.sourceId,
            now
          );
        } else {
          created += this.escalateDeviceCommunication(event, now);
        }
        continue;
      }
      if (event.sourceType !== "ALARM") continue;
      if (event.eventType === "ALARM_ACKNOWLEDGED" || event.eventType === "ALARM_RECOVERED") {
        this.deliveries.cancelOpenForSource("ALARM", event.sourceId, now.toISOString());
        this.consumeAlarmEvents(event.sourceId, now.toISOString());
        continue;
      }
      if (event.eventType !== "ALARM_TRIGGERED") continue;
      const context = this.alarmContext(Number(event.sourceId));
      if (!context || context.status !== "TRIGGERED") {
        this.deliveries.cancelOpenForSource("ALARM", event.sourceId, now.toISOString());
        this.events.markConsumed(event.id, now.toISOString());
        continue;
      }
      const elapsed = Math.max(
        0,
        Math.floor((now.getTime() - new Date(event.occurredAt).getTime()) / 1000)
      );
      for (const policy of this.policies.resolveDue(context.siteId, context.severity, elapsed)) {
        for (const step of policy.steps) {
          for (const channel of step.channels) {
            const eligible = this.recipients
              .resolveEligible(context.siteId, channel, context.severity)
              .filter((recipient) => recipient.role === step.recipient_role);
            for (const recipient of eligible) {
              const value = this.deliveries.create({
                notification_event_id: event.id,
                site_id: context.siteId,
                recipient_id: recipient.id,
                channel: channel as "EMAIL" | "SMS" | "WHATSAPP" | "TELEGRAM",
                severity: context.severity,
                idempotency_key: `delivery:${event.id}:${policy.id}:${step.position}:${recipient.id}:${channel}`,
              });
              if (value.created) created += 1;
            }
          }
        }
      }
    }
    return created;
  }

  private escalateDeviceCommunication(
    event: ReturnType<NotificationEventRepository["listPending"]>[number],
    now: Date
  ): number {
    if (event.eventType === "DEVICE_ONLINE") {
      const previouslyNotified = this.deliveries.listNotifiedRecipientsForDevice(event.sourceId);
      this.deliveries.cancelOpenForDeviceCommunication(event.sourceId, now.toISOString());
      let recovered = 0;
      for (const recipient of previouslyNotified) {
        if (
          this.deliveries.create({
            notification_event_id: event.id,
            site_id: recipient.site_id,
            recipient_id: recipient.recipient_id,
            channel: recipient.channel,
            severity: recipient.severity,
            idempotency_key: `device-recovery:${event.id}:${recipient.recipient_id}:${recipient.channel}`,
          }).created
        )
          recovered += 1;
      }
      this.events.markConsumed(event.id, now.toISOString());
      return recovered;
    }

    if (event.eventType !== "DEVICE_STALE" && event.eventType !== "DEVICE_OFFLINE") {
      this.events.markConsumed(event.id, now.toISOString());
      return 0;
    }

    const device = this.database
      .prepare("SELECT id,site_id FROM devices WHERE device_id=?")
      .get(event.sourceId) as { id: number; site_id: number } | undefined;
    if (!device) {
      this.events.markConsumed(event.id, now.toISOString());
      return 0;
    }

    const severity = event.eventType === "DEVICE_OFFLINE" ? "CRITICAL" : "WARNING";
    if (severity === "CRITICAL") {
      this.deliveries.cancelOpenForDeviceCommunication(event.sourceId, now.toISOString());
    }
    let created = 0;
    for (const channel of ["WHATSAPP", "TELEGRAM", "EMAIL", "SMS"] as const) {
      for (const recipient of this.recipients.resolveEligible(device.site_id, channel, severity)) {
        if (
          this.deliveries.create({
            notification_event_id: event.id,
            site_id: device.site_id,
            recipient_id: recipient.id,
            channel,
            severity,
            idempotency_key: `device:${device.id}:${event.id}:${recipient.id}:${channel}`,
          }).created
        ) {
          created += 1;
        }
      }
    }
    this.events.markConsumed(event.id, now.toISOString());
    return created;
  }

  private escalateHealth(id: number, eventId: number, sourceId: string, now: Date): number {
    const alarm = this.database
      .prepare(
        `SELECT a.status, a.code, p.policy_json AS policyJson, a.trigger_time AS triggeredAt, d.site_id AS siteId
      FROM controller_health_alarms a JOIN device_platform_bindings b ON b.platform_binding_id=a.binding_id
      JOIN devices d ON d.device_id=b.device_identity LEFT JOIN feature_policies p ON p.scope=a.binding_id WHERE a.id=?`
      )
      .get(id) as
      | { status: string; code?: string; policyJson?: string; triggeredAt: string; siteId: number }
      | undefined;
    if (!alarm || alarm.status !== "TRIGGERED") {
      this.deliveries.cancelOpenForSource("DEVICE", sourceId, now.toISOString());
      this.events.markConsumed(eventId, now.toISOString());
      return 0;
    }
    if (alarm.code === "MAINS_LOST" || alarm.code === "BATTERY_LOW") {
      const policy = alarm.policyJson ? JSON.parse(alarm.policyJson) : {};
      if (!policy.centralBatteryInstalled || !policy.powerAlarms) {
        // Disabled supervision is not measured recovery or acknowledgement. Resume after re-enable.
        this.deliveries.cancelOpenForSource("DEVICE", sourceId, now.toISOString());
        return 0;
      }
    }
    // Highest escalation: every eligible CRITICAL recipient immediately; repeat every 5 minutes until ACK/recovery.
    const window = Math.floor(Math.max(0, now.getTime() - Date.parse(alarm.triggeredAt)) / 300000);
    let created = 0;
    for (const channel of ["WHATSAPP", "TELEGRAM", "EMAIL", "SMS"] as const) {
      for (const recipient of this.recipients.resolveEligible(alarm.siteId, channel, "CRITICAL")) {
        if (
          this.deliveries.create({
            notification_event_id: eventId,
            site_id: alarm.siteId,
            recipient_id: recipient.id,
            channel,
            severity: "CRITICAL",
            idempotency_key: `health:${id}:${window}:${recipient.id}:${channel}`,
          }).created
        )
          created++;
      }
    }
    return created;
  }

  private alarmContext(alarmId: number): AlarmContext | undefined {
    return this.database
      .prepare(
        `SELECT alarms.status, alarms.severity, rooms.site_id AS siteId
      FROM alarms INNER JOIN sensors ON sensors.id = alarms.sensor_id
      INNER JOIN rooms ON rooms.id = sensors.room_id WHERE alarms.id = ?`
      )
      .get(alarmId) as AlarmContext | undefined;
  }

  private consumeAlarmEvents(sourceId: string, now: string) {
    this.database
      .prepare(
        `UPDATE notification_events SET consumed_at = ?
      WHERE source_type = 'ALARM' AND source_id = ? AND consumed_at IS NULL`
      )
      .run(now, sourceId);
  }
}
