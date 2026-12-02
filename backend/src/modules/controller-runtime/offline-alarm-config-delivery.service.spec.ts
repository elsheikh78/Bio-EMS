import Database from "better-sqlite3";
import { afterEach, describe, expect, it } from "vitest";
import {
  migration040,
} from "../../../database/sqlite/migrations/040_offline_alarm_config_revisions";
import { OfflineAlarmConfigDeliveryService } from "./offline-alarm-config-delivery.service";
import { createConfigDeliveryEnvelope } from "../controller-sync/offline-critical-config.contract";

function database() {
  const db = new Database(":memory:");
  db.pragma("foreign_keys=ON");
  db.exec(`
    CREATE TABLE sites(id INTEGER PRIMARY KEY,uuid TEXT,code TEXT,active INTEGER);
    CREATE TABLE devices(id INTEGER PRIMARY KEY,device_id TEXT,site_id INTEGER,status TEXT,activated INTEGER);
    CREATE TABLE device_platform_bindings(
      platform_binding_id TEXT PRIMARY KEY,device_identity TEXT,site_code TEXT,status TEXT
    );
    CREATE TABLE sensors(
      id INTEGER PRIMARY KEY,uuid TEXT,device_id INTEGER,channel INTEGER,enabled INTEGER,
      warning_low REAL,alarm_low REAL,warning_high REAL,alarm_high REAL,
      warning_delay_seconds INTEGER,critical_delay_seconds INTEGER
    );
    CREATE TABLE notification_recipients(
      id INTEGER PRIMARY KEY,uuid TEXT,site_id INTEGER,role TEXT,status TEXT
    );
    CREATE TABLE notification_recipient_endpoints(
      id INTEGER PRIMARY KEY,recipient_id INTEGER,channel TEXT,address TEXT,eligible_severities_json TEXT
    );
    CREATE TABLE escalation_policies(
      id INTEGER PRIMARY KEY,site_id INTEGER,status TEXT,eligible_severities_json TEXT
    );
    CREATE TABLE escalation_policy_steps(
      id INTEGER PRIMARY KEY,policy_id INTEGER,position INTEGER,delay_seconds INTEGER,
      recipient_role TEXT,channels_json TEXT
    );
    INSERT INTO sites VALUES(1,'e70cb67a-0ab0-4e57-ac61-d6142990ca37','SITE1',1);
    INSERT INTO devices VALUES(1,'CTRL1',1,'active',1);
    INSERT INTO device_platform_bindings VALUES(
      '11111111-1111-4111-8111-111111111111','CTRL1','SITE1','ACTIVE'
    );
    INSERT INTO sensors VALUES(
      1,'8ae946c2-1424-44e8-b98d-ae2fd2f2273e',1,1,1,3,2,7,8,10,30
    );
    INSERT INTO notification_recipients VALUES(
      1,'b3d90e36-faf5-4a46-96dc-376dbc1475cb',1,'QUALITY','active'
    );
    INSERT INTO notification_recipient_endpoints VALUES(
      1,1,'SMS','+201001234567','["WARNING","CRITICAL"]'
    );
    INSERT INTO escalation_policies VALUES(1,1,'active','["CRITICAL"]');
    INSERT INTO escalation_policy_steps VALUES(1,1,1,0,'QUALITY','["SMS"]');
  `);
  migration040.up(db);
  return db;
}

describe("OfflineAlarmConfigDeliveryService", () => {
  let db: Database.Database | undefined;
  afterEach(() => db?.close());

  it("builds a versioned config from live Site sensors, recipients and escalation policy", () => {
    db = database();
    const service = new OfflineAlarmConfigDeliveryService(db, 200);
    const chunks: string[] = [];
    let offset = 0;
    let chunk = service.getChunk(
      "11111111-1111-4111-8111-111111111111",
      offset,
      new Date("2026-11-29T12:00:00Z")
    );
    expect(chunk).toMatchObject({ available: true, config_version: 1, offset: 0, done: false });
    while (true) {
      chunks.push(chunk.data);
      offset += Buffer.byteLength(chunk.data, "utf8");
      if (chunk.done) break;
      chunk = service.getChunk(
        "11111111-1111-4111-8111-111111111111",
        offset,
        new Date("2026-11-29T12:00:01Z")
      );
    }
    const first = service.getChunk(
      "11111111-1111-4111-8111-111111111111",
      0,
      new Date("2026-11-29T12:00:00Z")
    );
    const json = chunks.join("");
    const bundle = JSON.parse(json);
    expect(createConfigDeliveryEnvelope(bundle).checksum_sha256).toBe(first.checksum_sha256);
    expect(bundle.sms_failover.enabled).toBe(true);
    expect(bundle.sensors[0]).toMatchObject({
      channel: 1,
      warning_delay_seconds: 10,
      critical_delay_seconds: 30,
    });
    expect(bundle.sms_targets[0].eligible_severities).toEqual(["WARNING", "CRITICAL"]);
    expect(bundle.critical_escalation_steps).toEqual([
      { position: 1, delay_seconds: 0, recipient_uuid: "b3d90e36-faf5-4a46-96dc-376dbc1475cb" },
    ]);
  });

  it("keeps config version stable until the effective inputs change", () => {
    db = database();
    const service = new OfflineAlarmConfigDeliveryService(db, 700);
    const first = service.getChunk(
      "11111111-1111-4111-8111-111111111111",
      0,
      new Date("2026-11-29T12:00:00Z")
    );
    const second = service.getChunk(
      "11111111-1111-4111-8111-111111111111",
      0,
      new Date("2026-11-29T12:05:00Z")
    );
    const readBundle = (issuedAt: string) => {
      const chunks: string[] = [];
      let offset = 0;
      while (true) {
        const chunk = service.getChunk(
          "11111111-1111-4111-8111-111111111111",
          offset,
          new Date(issuedAt)
        );
        expect(chunk.available).toBe(true);
        chunks.push(chunk.data);
        offset += Buffer.byteLength(chunk.data, "utf8");
        if (chunk.done) break;
      }
      return JSON.parse(chunks.join("")) as { issued_at: string };
    };
    expect(second.config_version).toBe(first.config_version);
    expect(second.checksum_sha256).toBe(first.checksum_sha256);
    expect(readBundle("2026-11-29T12:05:00Z").issued_at).toBe(
      readBundle("2026-11-29T12:00:00Z").issued_at
    );
    db.prepare("UPDATE sensors SET warning_high=6 WHERE id=1").run();
    const updated = service.getChunk(
      "11111111-1111-4111-8111-111111111111",
      0,
      new Date("2026-11-29T12:06:00Z")
    );
    expect(updated.config_version).toBe(2);
    expect(updated.checksum_sha256).not.toBe(first.checksum_sha256);
    db.prepare("UPDATE sensors SET warning_high=7 WHERE id=1").run();
    const reverted = service.getChunk(
      "11111111-1111-4111-8111-111111111111",
      0,
      new Date("2026-11-29T12:07:00Z")
    );
    expect(reverted.config_version).toBe(3);
    expect(reverted.checksum_sha256).not.toBe(first.checksum_sha256);
    const firstContentHash = db
      .prepare(
        "SELECT content_hash FROM offline_alarm_config_revisions WHERE device_identity=? AND config_version=1"
      )
      .get("CTRL1") as { content_hash: string };
    const revertedContentHash = db
      .prepare(
        "SELECT content_hash FROM offline_alarm_config_revisions WHERE device_identity=? AND config_version=3"
      )
      .get("CTRL1") as { content_hash: string };
    expect(revertedContentHash.content_hash).toBe(firstContentHash.content_hash);
  });

  it("delivers a Warning-only configuration without requiring Critical escalation steps", () => {
    db = database();
    db.prepare(
      "UPDATE sensors SET alarm_low=NULL,alarm_high=NULL,warning_low=3,warning_high=7 WHERE id=1"
    ).run();
    db.prepare("UPDATE escalation_policies SET status='inactive' WHERE id=1").run();
    db.prepare(
      "UPDATE notification_recipient_endpoints SET eligible_severities_json='[\"WARNING\"]' WHERE id=1"
    ).run();
    const service = new OfflineAlarmConfigDeliveryService(db);
    const chunk = service.getChunk("11111111-1111-4111-8111-111111111111", 0);
    expect(chunk.available).toBe(true);
    const bundle = JSON.parse(chunk.data);
    expect(bundle.sms_failover.enabled).toBe(true);
    expect(bundle.sensors).toHaveLength(1);
    expect(bundle.sensors[0]).toMatchObject({
      alarm_low: null,
      alarm_high: null,
      warning_low: 3,
      warning_high: 7,
    });
    expect(bundle.critical_escalation_steps).toEqual([]);
  });

  it("does not route Critical escalation to recipients configured for Warning only", () => {
    db = database();
    db.prepare(
      "UPDATE notification_recipient_endpoints SET eligible_severities_json='[\"WARNING\"]' WHERE id=1"
    ).run();
    const service = new OfflineAlarmConfigDeliveryService(db);
    const chunk = service.getChunk("11111111-1111-4111-8111-111111111111", 0);
    const bundle = JSON.parse(chunk.data);
    expect(bundle.sms_failover.enabled).toBe(false);
    expect(bundle.sms_targets[0].eligible_severities).toEqual(["WARNING"]);
    expect(bundle.critical_escalation_steps).toEqual([]);
  });

  it("sends a disabled bundle when the Site or controller is inactive", () => {
    db = database();
    const service = new OfflineAlarmConfigDeliveryService(db);
    db.prepare("UPDATE sites SET active=0 WHERE id=1").run();
    const inactive = service.getChunk("11111111-1111-4111-8111-111111111111", 0);
    expect(inactive.available).toBe(true);
    const bundle = JSON.parse(inactive.data);
    expect(bundle).toMatchObject({
      sensors: [],
      sms_failover: { enabled: false },
      sms_targets: [],
      critical_escalation_steps: [],
    });
  });

  it("fails closed when the binding or effective alarm sensors are missing", () => {
    db = database();
    const service = new OfflineAlarmConfigDeliveryService(db);
    expect(service.getChunk("missing-binding", 0)).toMatchObject({
      available: false,
      reason: "CONFIGURATION_NOT_READY",
      done: true,
    });
    db.prepare("UPDATE sensors SET enabled=0 WHERE id=1").run();
    const disabled = service.getChunk("11111111-1111-4111-8111-111111111111", 0);
    expect(disabled.available).toBe(true);
    const bundle = JSON.parse(disabled.data);
    expect(bundle).toMatchObject({
      sensors: [],
      sms_failover: { enabled: false },
      sms_targets: [],
      critical_escalation_steps: [],
    });
  });

  it("chunks UTF-8 configuration by byte offsets without splitting code points", () => {
    db = database();
    const deviceId = "CTRL-温度-😀";
    db.prepare("UPDATE devices SET device_id=? WHERE id=1").run(deviceId);
    db.prepare("UPDATE device_platform_bindings SET device_identity=?").run(deviceId);
    const service = new OfflineAlarmConfigDeliveryService(db, 128);
    const chunks: string[] = [];
    let offset = 0;
    let chunk = service.getChunk("11111111-1111-4111-8111-111111111111", offset);
    while (true) {
      chunks.push(chunk.data);
      offset += Buffer.byteLength(chunk.data, "utf8");
      if (chunk.done) break;
      chunk = service.getChunk("11111111-1111-4111-8111-111111111111", offset);
    }
    const json = chunks.join("");
    expect(chunks.length).toBeGreaterThan(1);
    expect(json).not.toContain("\uFFFD");
    expect(JSON.parse(json).device_id).toBe(deviceId);
    const bytes = Buffer.from(json, "utf8");
    const continuation = bytes.findIndex(
      (value, index) => index > 0 && (value & 0xc0) === 0x80
    );
    expect(continuation).toBeGreaterThan(0);
    expect(() =>
      service.getChunk("11111111-1111-4111-8111-111111111111", continuation)
    ).toThrow("UTF-8 character boundary");
  });
});
