import type Database from "better-sqlite3";
import { sqlite } from "../../../database/sqlite/client";
import { DeviceRepository, type Device } from "../../repositories/device.repository";
import { NotificationEventRepository } from "../notification/notification-event.repository";
import { deriveCommunicationStatus } from "../../services/device-health.service";

type CommunicationState = "ONLINE" | "STALE" | "OFFLINE" | "NOT_OPERATIONAL" | "NEVER_SEEN";

interface StateRow {
  status: CommunicationState;
  last_seen_at: string | null;
}

export interface DeviceCommunicationMonitorResult {
  inspected: number;
  transitioned: number;
  events: number;
}

export class DeviceCommunicationMonitor {
  constructor(private readonly db: Database.Database = sqlite) {}

  tick(now: Date = new Date()): DeviceCommunicationMonitorResult {
    const devices = new DeviceRepository(this.db).getAll();
    const events = new NotificationEventRepository(this.db);
    const result: DeviceCommunicationMonitorResult = { inspected: 0, transitioned: 0, events: 0 };

    this.db.transaction(() => {
      for (const device of devices) {
        if (device.status !== "active" || device.activated !== 1 || device.id === undefined)
          continue;
        result.inspected += 1;
        const next = deriveCommunicationStatus(device, now) as CommunicationState;
        const previous = this.db
          .prepare("SELECT status,last_seen_at FROM device_communication_state WHERE device_id=?")
          .get(device.id) as StateRow | undefined;

        if (previous?.status === next) continue;
        if (
          (!previous ||
            previous.status === "NEVER_SEEN" ||
            previous.status === "NOT_OPERATIONAL") &&
          next === "ONLINE"
        ) {
          this.saveState(device, next, now);
          continue;
        }
        if (next === "NEVER_SEEN" || next === "NOT_OPERATIONAL") {
          this.saveState(device, next, now);
          continue;
        }

        const eventType =
          next === "STALE"
            ? "DEVICE_STALE"
            : next === "OFFLINE"
              ? "DEVICE_OFFLINE"
              : "DEVICE_ONLINE";
        const transitionKey = [
          "device",
          device.uuid,
          eventType.toLowerCase(),
          device.last_seen_at ?? "never-seen",
        ].join(":");
        const queued = events.enqueue({
          eventType,
          sourceType: "DEVICE",
          sourceId: device.device_id,
          deduplicationKey: transitionKey,
          occurredAt: now.toISOString(),
          payload: {
            deviceId: device.device_id,
            deviceUuid: device.uuid,
            siteId: device.site_id,
            previousStatus: previous?.status ?? "UNKNOWN",
            communicationStatus: next,
            lastSeenAt: device.last_seen_at ?? null,
            observedAt: now.toISOString(),
            severity: next === "OFFLINE" ? "CRITICAL" : "WARNING",
            priority: next === "OFFLINE" ? "HIGHEST" : "NORMAL",
          },
        });
        result.events += queued.created ? 1 : 0;
        this.saveState(device, next, now);
        result.transitioned += 1;
      }
    })();

    return result;
  }

  private saveState(device: Device, status: CommunicationState, now: Date): void {
    this.db
      .prepare(
        `
      INSERT INTO device_communication_state(device_id,status,last_seen_at,transitioned_at,updated_at)
      VALUES(?,?,?,?,?)
      ON CONFLICT(device_id) DO UPDATE SET
        status=excluded.status,
        last_seen_at=excluded.last_seen_at,
        transitioned_at=excluded.transitioned_at,
        updated_at=excluded.updated_at
    `
      )
      .run(device.id, status, device.last_seen_at ?? null, now.toISOString(), now.toISOString());
  }
}
