import { randomUUID } from "node:crypto";
import { sqlite } from "../../database/sqlite/client";

export interface Site {
  id?: number;

  uuid?: string;

  code: string;

  name: string;

  location?: string;

  timezone?: string;

  active?: number;

  created_at?: string | null;
}

export class SiteRepository {
  create(site: Site): number {
    const stmt = sqlite.prepare(`
            INSERT INTO sites
            (
                uuid,
                code,
                name,
                location,
                timezone,
                active
            )
            VALUES (?, ?, ?, ?, ?, ?)
        `);

    const result = stmt.run(
      site.uuid ?? randomUUID(),
      site.code,
      site.name,
      site.location ?? null,
      site.timezone ?? null,
      site.active ?? 1
    );

    return Number(result.lastInsertRowid);
  }

  getAll(): Site[] {
    const stmt = sqlite.prepare(`
            SELECT *
            FROM sites
            ORDER BY id
        `);

    return stmt.all() as Site[];
  }

  findById(id: number): Site | undefined {
    const stmt = sqlite.prepare(`
            SELECT *
            FROM sites
            WHERE id = ?
            LIMIT 1
        `);

    return stmt.get(id) as Site | undefined;
  }
}
