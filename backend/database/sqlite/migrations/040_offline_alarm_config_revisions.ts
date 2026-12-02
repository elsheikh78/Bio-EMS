import type Database from "better-sqlite3";

export const migration040 = {
  version: 40,
  description: "Persist versioned offline alarm configuration snapshots for Main",
  up(database: Database.Database): void {
    database.exec(`
      CREATE TABLE IF NOT EXISTS offline_alarm_config_revisions (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        site_id INTEGER NOT NULL REFERENCES sites(id) ON DELETE RESTRICT,
        device_identity TEXT NOT NULL,
        config_version INTEGER NOT NULL CHECK(config_version > 0),
        content_hash TEXT NOT NULL CHECK(length(content_hash)=64),
        checksum_sha256 TEXT NOT NULL CHECK(length(checksum_sha256)=64),
        bundle_json TEXT NOT NULL CHECK(json_valid(bundle_json)),
        created_at TEXT NOT NULL,
        UNIQUE(device_identity, config_version)
      );
      CREATE TABLE IF NOT EXISTS offline_alarm_config_current (
        device_identity TEXT PRIMARY KEY,
        site_id INTEGER NOT NULL REFERENCES sites(id) ON DELETE RESTRICT,
        revision_id INTEGER NOT NULL UNIQUE REFERENCES offline_alarm_config_revisions(id) ON DELETE RESTRICT,
        updated_at TEXT NOT NULL
      );
      CREATE TRIGGER IF NOT EXISTS offline_alarm_config_revisions_no_update
        BEFORE UPDATE ON offline_alarm_config_revisions
        BEGIN SELECT RAISE(ABORT,'offline alarm config revisions are immutable'); END;
      CREATE TRIGGER IF NOT EXISTS offline_alarm_config_revisions_no_delete
        BEFORE DELETE ON offline_alarm_config_revisions
        BEGIN SELECT RAISE(ABORT,'offline alarm config revisions are immutable'); END;
    `);
  },
};
