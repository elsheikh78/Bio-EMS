import type Database from "better-sqlite3";

export const migration038 = {
  version: 38,
  description: "Durable Device communication transition state",
  up(database: Database.Database): void {
    database.exec(`
      CREATE TABLE IF NOT EXISTS device_communication_state (
        device_id INTEGER PRIMARY KEY REFERENCES devices(id) ON DELETE RESTRICT,
        status TEXT NOT NULL CHECK(status IN ('ONLINE','STALE','OFFLINE','NOT_OPERATIONAL','NEVER_SEEN')),
        last_seen_at TEXT,
        transitioned_at TEXT NOT NULL,
        updated_at TEXT NOT NULL
      );
      CREATE INDEX IF NOT EXISTS idx_device_communication_state_status
        ON device_communication_state(status, updated_at);
    `);
  },
};
