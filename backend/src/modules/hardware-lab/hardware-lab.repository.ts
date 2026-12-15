import type Database from "better-sqlite3";
import { sqlite } from "../../../database/sqlite/client";

// Historical evidence only. Collect new evidence in the standalone Hardware Tester.
export class HardwareLabRepository {
  constructor(private readonly database: Database.Database = sqlite) {}

  listRuns(limit = 50) {
    return this.database
      .prepare(
        `SELECT id, run_code, prototype_type, status, operator, main_hardware_uid, sim_serial,
                hardware_profile_rev, test_profile_rev, notes, created_at, started_at,
                completed_at, updated_at
         FROM hardware_test_runs
         ORDER BY created_at DESC
         LIMIT ?`
      )
      .all(Math.max(1, Math.min(200, limit)));
  }

  getRun(runId: string) {
    const run = this.database.prepare("SELECT * FROM hardware_test_runs WHERE id = ?").get(runId);
    if (!run) return undefined;
    return {
      run,
      steps: this.database
        .prepare(`SELECT * FROM hardware_test_steps WHERE run_id = ? ORDER BY sequence ASC`)
        .all(runId),
      firmware: this.database
        .prepare(
          `SELECT * FROM hardware_test_firmware WHERE run_id = ? ORDER BY recorded_at DESC, id DESC`
        )
        .all(runId),
      measurements: this.database
        .prepare(
          `SELECT * FROM hardware_test_measurements WHERE run_id = ? ORDER BY recorded_at ASC, id ASC`
        )
        .all(runId),
      events: this.database
        .prepare(
          `SELECT * FROM hardware_test_events WHERE run_id = ? ORDER BY recorded_at ASC, id ASC`
        )
        .all(runId),
    };
  }
}
