import type Database from "better-sqlite3";
import { sqlite } from "./client";
import { MigrationRepository } from "./migration.repository";

import { migration001 } from "./migrations/001_initial_schema";
import { migration002 } from "./migrations/002_add_warning_thresholds";
import { migration003 } from "./migrations/003_create_users";
import { migration004 } from "./migrations/004_add_alarm_acknowledging_user";
import { migration005 } from "./migrations/005_add_sensor_calibration_foundation";
import { migration006 } from "./migrations/006_create_calibration_records";
import { migration007 } from "./migrations/007_add_device_communication_health";
import { migration008 } from "./migrations/008_create_notification_events";
import { migration009 } from "./migrations/009_create_platform_principals";
import { migration010 } from "./migrations/010_create_audit_events";
import { migration011 } from "./migrations/011_add_alarm_delay_configuration";
import { migration012 } from "./migrations/012_create_notification_recipients";
import { migration013 } from "./migrations/013_create_escalation_policies";
import { migration014 } from "./migrations/014_create_device_communication_events";
import { migration015 } from "./migrations/015_create_notification_deliveries";
import { migration016 } from "./migrations/016_add_notification_attempt_phases";
import { migration017 } from "./migrations/017_create_commissioning_evidence";
import { migration018 } from "./migrations/018_create_commercial_operations";
import { migration019 } from "./migrations/019_create_customer_ownership";
import { migration020 } from "./migrations/020_create_installation_lifecycle";
import { migration021 } from "./migrations/021_add_telegram_notification_channel";
import { migration022 } from "./migrations/022_create_site_bound_licensing_domain";
import { migration023 } from "./migrations/023_create_licensing_activation_workflow";
import { migration024 } from "./migrations/024_create_licensing_governance";
import { migration025 } from "./migrations/025_create_owner_commissioning_receipts";
import { migration026 } from "./migrations/026_harden_owner_access";
import { migration027 } from "./migrations/027_create_communication_channel_configs";
import { migration028 } from "./migrations/028_create_password_recovery_domain";
import { migration029 } from "./migrations/029_create_platform_backup_schedule";
import { migration030 } from "./migrations/030_create_device_platform_pairing";
import { migration031 } from "./migrations/031_create_hardware_qualification_lab";
import { migration032 } from "./migrations/032_add_device_telemetry_credentials";

import { migration033 } from "./migrations/033_create_admin_offline_recovery";
import { migration035 } from "./migrations/035_company_license_snapshot";
import { migration034 } from "./migrations/034_create_company_connection";

import { migration036 } from "./migrations/036_main_resilience";

export interface Migration {
  version: number;

  description: string;

  up(database: Database.Database): void;
}

import { migration037 } from "./migrations/037_controller_network_settings";
import { migration038 } from "./migrations/038_device_communication_state";
import { migration039 } from "./migrations/039_site_uuid";
import { migration040 } from "./migrations/040_offline_alarm_config_revisions";

const migrations: Migration[] = [
  migration001,
  migration002,
  migration003,
  migration004,
  migration005,
  migration006,
  migration007,
  migration008,
  migration009,
  migration010,
  migration011,
  migration012,
  migration013,
  migration014,
  migration015,
  migration016,
  migration017,
  migration018,
  migration019,
  migration020,
  migration021,
  migration022,
  migration023,
  migration024,
  migration025,
  migration026,
  migration027,
  migration028,
  migration029,
  migration030,
  migration031,
  migration032,
  migration033,
  migration034,
  migration035,
  migration036,
  migration037,
  migration038,
  migration039,
  migration040,
];

export function runMigrations(
  database: Database.Database = sqlite,
  registeredMigrations: Migration[] = migrations
): void {
  ensureMigrationTable(database);

  const repository = new MigrationRepository(database);

  for (const migration of registeredMigrations) {
    if (repository.hasMigration(migration.version)) {
      continue;
    }

    console.log(`Running migration ${migration.version}: ${migration.description}`);

    database.transaction(() => {
      migration.up(database);
      repository.recordMigration(migration.version, migration.description);
    })();

    console.log(`Migration ${migration.version} completed`);
  }
}

function ensureMigrationTable(database: Database.Database): void {
  database.exec(`

        CREATE TABLE IF NOT EXISTS schema_migrations (

            version INTEGER PRIMARY KEY,

            description TEXT NOT NULL,

            applied_at DATETIME DEFAULT CURRENT_TIMESTAMP

        );

    `);
}
