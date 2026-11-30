import { randomUUID } from "node:crypto";
import type Database from "better-sqlite3";

export const migration039 = {
  version: 39,
  description: "Add stable Site UUID identity for controller alarm configuration",
  up(database: Database.Database): void {
    const columns = database.prepare("PRAGMA table_info(sites)").all() as Array<{ name: string }>;
    if (!columns.some((column) => column.name === "uuid")) {
      database.exec("ALTER TABLE sites ADD COLUMN uuid TEXT");
    }
    const missing = database
      .prepare("SELECT id FROM sites WHERE uuid IS NULL OR uuid=''")
      .all() as Array<{ id: number }>;
    const update = database.prepare(
      "UPDATE sites SET uuid=? WHERE id=? AND (uuid IS NULL OR uuid='')"
    );
    for (const row of missing) update.run(randomUUID(), row.id);
    database.exec(
      "CREATE UNIQUE INDEX IF NOT EXISTS idx_sites_uuid ON sites(uuid) WHERE uuid IS NOT NULL"
    );
  },
};
