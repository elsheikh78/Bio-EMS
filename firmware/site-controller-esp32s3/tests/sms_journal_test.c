#include "sms_journal.h"
#include "esp_timer.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int64_t fake_time_us = 1000;
int64_t esp_timer_get_time(void) { return ++fake_time_us; }

int main(void) {
  const char *directory = "/tmp/bioems-sms-journal-test";
  const char *parent_key = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  const char *recovery_key = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
  const char *unknown_parent_key = "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc";
  const char *unknown_recovery_key = "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd";
  const char *mismatch_recovery_key = "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee";
  const char *recipient = "11111111-1111-4111-8111-111111111111";
  const char *other_recipient = "22222222-2222-4222-8222-222222222222";
  const char *phone = "+201001234567";
  const char *message = "BIO-EMS CRITICAL CH1 2.0C 2026-12-02T07:00Z EVT12345678";
  const char *recovery_message = "BIO-EMS RECOVERY CH1 5.0C 2026-12-02T07:05Z EVT12345678";
  char path[256];
  snprintf(path, sizeof(path), "%s/%s.json", directory, parent_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, parent_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.json", directory, recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.json", directory, unknown_parent_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, unknown_parent_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.json", directory, unknown_recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, unknown_recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.json", directory, mismatch_recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, mismatch_recovery_key);
  unlink(path);
  rmdir(directory);

  assert(bioems_sms_journal_open());
  assert(bioems_sms_journal_queue(parent_key, recipient, phone, message));
  assert(bioems_sms_journal_start(parent_key));
  assert(bioems_sms_journal_finish(parent_key, BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED));
  snprintf(path, sizeof(path), "%s/%s.json", directory, parent_key);
  FILE *parent_file = fopen(path, "rb");
  assert(parent_file);
  char parent_json[1024];
  size_t parent_length = fread(parent_json, 1, sizeof(parent_json) - 1, parent_file);
  assert(!ferror(parent_file));
  fclose(parent_file);
  parent_json[parent_length] = 0;
  cJSON *parent_record = cJSON_Parse(parent_json);
  assert(parent_record);
  assert(!cJSON_GetObjectItemCaseSensitive(parent_record, "phone"));
  assert(!cJSON_GetObjectItemCaseSensitive(parent_record, "message"));
  cJSON_Delete(parent_record);

  assert(bioems_sms_journal_queue_recovery(
      recovery_key, parent_key, recipient, phone, recovery_message));
  assert(bioems_sms_journal_queue(unknown_parent_key, recipient, phone, message));
  assert(bioems_sms_journal_start(unknown_parent_key));
  assert(bioems_sms_journal_finish(unknown_parent_key, BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN));
  assert(bioems_sms_journal_queue_recovery(
      unknown_recovery_key, unknown_parent_key, recipient, phone, recovery_message));
  assert(bioems_sms_journal_queue_recovery(
      mismatch_recovery_key, parent_key, other_recipient, phone, recovery_message));
  bioems_sms_journal_status_t status;
  assert(bioems_sms_journal_get_status(recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_QUEUED);

  /* Simulate Main reboot: QUEUED recovery becomes NOT_SUBMITTED, payload remains durable. */
  assert(bioems_sms_journal_open());
  assert(bioems_sms_journal_finish(unknown_recovery_key, BIOEMS_SMS_JOURNAL_CANCELLED));
  assert(bioems_sms_journal_get_status(unknown_recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_CANCELLED);
  snprintf(path, sizeof(path), "%s/%s.json", directory, unknown_recovery_key);
  FILE *suppressed_file = fopen(path, "rb");
  assert(suppressed_file);
  char suppressed_json[1024];
  size_t suppressed_length = fread(suppressed_json, 1, sizeof(suppressed_json) - 1, suppressed_file);
  assert(!ferror(suppressed_file));
  fclose(suppressed_file);
  suppressed_json[suppressed_length] = 0;
  cJSON *suppressed_record = cJSON_Parse(suppressed_json);
  assert(suppressed_record);
  assert(!cJSON_GetObjectItemCaseSensitive(suppressed_record, "phone"));
  assert(!cJSON_GetObjectItemCaseSensitive(suppressed_record, "message"));
  assert(!cJSON_GetObjectItemCaseSensitive(suppressed_record, "parent_alert_key"));
  cJSON_Delete(suppressed_record);
  bioems_sms_journal_recovery_job_t pending[2] = {0};
  size_t pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 2, &pending_count));
  assert(pending_count == 1); /* Unknown parent and mismatched recipient must never replay. */
  assert(strcmp(pending[0].idempotency_key, recovery_key) == 0);
  assert(strcmp(pending[0].parent_alert_key, parent_key) == 0);
  assert(strcmp(pending[0].recipient_uuid, recipient) == 0);
  assert(strcmp(pending[0].phone, phone) == 0);
  assert(strcmp(pending[0].message, recovery_message) == 0);

  assert(bioems_sms_journal_requeue(recovery_key));
  assert(bioems_sms_journal_finish(recovery_key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED));
  pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 2, &pending_count));
  assert(pending_count == 1);

  /* Platform recovery cancels a queued/not-submitted recovery to avoid stale replay. */
  assert(bioems_sms_journal_requeue(recovery_key));
  assert(bioems_sms_journal_cancel_pending_recoveries());
  pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 2, &pending_count));
  assert(pending_count == 0);
  assert(bioems_sms_journal_finish(recovery_key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED));
  assert(bioems_sms_journal_get_status(recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_CANCELLED);
  assert(!bioems_sms_journal_queue_recovery(
      recovery_key, parent_key, recipient, phone, recovery_message));

  snprintf(path, sizeof(path), "%s/%s.json", directory, recovery_key);
  FILE *cancelled_file = fopen(path, "rb");
  assert(cancelled_file);
  char cancelled_json[1024];
  size_t cancelled_length = fread(cancelled_json, 1, sizeof(cancelled_json) - 1, cancelled_file);
  assert(!ferror(cancelled_file));
  fclose(cancelled_file);
  cancelled_json[cancelled_length] = 0;
  cJSON *cancelled_record = cJSON_Parse(cancelled_json);
  assert(cancelled_record);
  assert(!cJSON_GetObjectItemCaseSensitive(cancelled_record, "parent_alert_key"));
  assert(!cJSON_GetObjectItemCaseSensitive(cancelled_record, "phone"));
  assert(!cJSON_GetObjectItemCaseSensitive(cancelled_record, "message"));
  cJSON_Delete(cancelled_record);

  snprintf(path, sizeof(path), "%s/%s.json", directory, recovery_key);
  FILE *file = fopen(path, "rb");
  assert(file);
  char json[1024];
  size_t length = fread(json, 1, sizeof(json) - 1, file);
  assert(!ferror(file));
  fclose(file);
  json[length] = 0;
  cJSON *valid_json = cJSON_Parse(json);
  assert(valid_json);
  cJSON_Delete(valid_json);
  char *attempts = strstr(json, "\"attempts\":");
  assert(attempts);
  attempts += strlen("\"attempts\":");
  assert(*attempts == '0');
  *attempts = '1'; /* Valid JSON, stale integrity_sha256. */
  file = fopen(path, "wb");
  assert(file);
  assert(fwrite(json, 1, length, file) == length);
  assert(fclose(file) == 0);
  valid_json = cJSON_Parse(json);
  assert(valid_json);
  cJSON_Delete(valid_json);
  assert(!bioems_sms_journal_open());
  puts("SMS journal SHA-256 integrity fail-closed: PASS");

  const char *legacy =
      "{\"idempotency_key\":\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\","
      "\"recipient_uuid\":\"11111111-1111-4111-8111-111111111111\","
      "\"status\":\"MODEM_ACCEPTED\",\"attempts\":1,\"updated_at_us\":1001}";
  file = fopen(path, "wb");
  assert(file);
  assert(fwrite(legacy, 1, strlen(legacy), file) == strlen(legacy));
  assert(fclose(file) == 0);
  valid_json = cJSON_Parse(legacy);
  assert(valid_json);
  cJSON_Delete(valid_json);
  assert(!bioems_sms_journal_open());
  puts("Legacy SMS journal without integrity hash fails closed: PASS");
  puts("Durable recovery replay and Platform-recovery cancellation: PASS");
  return 0;
}
