import Database from "better-sqlite3";
import { afterEach, describe, expect, it } from "vitest";
import { migration008 } from "../../../database/sqlite/migrations/008_create_notification_events";
import { migration038 } from "../../../database/sqlite/migrations/038_device_communication_state";
import { DeviceCommunicationMonitor } from "./device-communication-monitor";

function database() {
  const db = new Database(":memory:");
  db.exec(`
    CREATE TABLE devices(
      id INTEGER PRIMARY KEY, uuid TEXT NOT NULL UNIQUE, device_id TEXT NOT NULL UNIQUE,
      site_id INTEGER NOT NULL, device_type TEXT NOT NULL, protocol TEXT NOT NULL,
      status TEXT NOT NULL DEFAULT 'pending', activated INTEGER NOT NULL DEFAULT 0,
      last_seen_at TEXT, last_heartbeat_at TEXT
    );
    INSERT INTO devices VALUES(1,'49db1d2a-95cc-4ad9-bdcb-823d8a29890f','ZC-FW-001',1,
      'zone-controller-firmware','https','active',1,'2026-11-29T10:00:00.000Z',NULL);
  `);
  migration008.up(db);
  migration038.up(db);
  return db;
}

describe("DeviceCommunicationMonitor", () => {
  let db: Database.Database | undefined;
  afterEach(() => db?.close());

  it("records a fresh device baseline without emitting a false online event", () => {
    db = database();
    const monitor = new DeviceCommunicationMonitor(db);
    expect(monitor.tick(new Date("2026-11-29T10:01:00.000Z"))).toEqual({
      inspected: 1,
      transitioned: 0,
      events: 0,
    });
    expect(db.prepare("SELECT status FROM device_communication_state").get()).toEqual({
      status: "ONLINE",
    });
    expect(db.prepare("SELECT * FROM notification_events").all()).toHaveLength(0);
  });

  it("emits STALE then OFFLINE once for a missing heartbeat", () => {
    db = database();
    const monitor = new DeviceCommunicationMonitor(db);
    monitor.tick(new Date("2026-11-29T10:01:00.000Z"));
    expect(monitor.tick(new Date("2026-11-29T10:03:01.000Z")).events).toBe(1);
    expect(monitor.tick(new Date("2026-11-29T10:06:00.000Z")).events).toBe(1);
    expect(monitor.tick(new Date("2026-11-29T10:07:00.000Z")).events).toBe(0);
    const types = db.prepare("SELECT event_type FROM notification_events ORDER BY id").all();
    expect(types).toEqual([{ event_type: "DEVICE_STALE" }, { event_type: "DEVICE_OFFLINE" }]);
  });

  it("emits one ONLINE recovery after a fresh heartbeat returns", () => {
    db = database();
    const monitor = new DeviceCommunicationMonitor(db);
    monitor.tick(new Date("2026-11-29T10:01:00.000Z"));
    monitor.tick(new Date("2026-11-29T10:06:00.000Z"));
    db.prepare("UPDATE devices SET last_seen_at=? WHERE id=1").run("2026-11-29T10:06:10.000Z");
    expect(monitor.tick(new Date("2026-11-29T10:06:11.000Z")).events).toBe(1);
    expect(monitor.tick(new Date("2026-11-29T10:06:20.000Z")).events).toBe(0);
    const types = db.prepare("SELECT event_type FROM notification_events ORDER BY id").all();
    expect(types).toEqual([{ event_type: "DEVICE_OFFLINE" }, { event_type: "DEVICE_ONLINE" }]);
  });

  it("does not send an ONLINE recovery notification for the first-ever heartbeat", () => {
    db = database();
    db.prepare("UPDATE devices SET last_seen_at=NULL WHERE id=1").run();
    const monitor = new DeviceCommunicationMonitor(db);
    monitor.tick(new Date("2026-11-29T10:00:00.000Z"));
    db.prepare("UPDATE devices SET last_seen_at=? WHERE id=1").run("2026-11-29T10:10:00.000Z");
    expect(monitor.tick(new Date("2026-11-29T10:10:01.000Z")).events).toBe(0);
    expect(db.prepare("SELECT status FROM device_communication_state").get()).toEqual({
      status: "ONLINE",
    });
    expect(db.prepare("SELECT * FROM notification_events").all()).toHaveLength(0);
  });

  it("does not generate offline alerts for devices that have never checked in", () => {
    db = database();
    db.prepare("UPDATE devices SET last_seen_at=NULL WHERE id=1").run();
    const monitor = new DeviceCommunicationMonitor(db);
    expect(monitor.tick(new Date("2026-11-29T10:10:00.000Z")).events).toBe(0);
    expect(db.prepare("SELECT * FROM notification_events").all()).toHaveLength(0);
  });
});
