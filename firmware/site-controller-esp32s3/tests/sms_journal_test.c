#include "sms_journal.h"
#include "esp_timer.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int64_t fake_time_us = 1000;
int64_t esp_timer_get_time(void) { return ++fake_time_us; }

static void assert_payload_scrubbed(const char *directory, const char *key) {
  char path[256];
  snprintf(path, sizeof(path), "%s/%s.json", directory, key);
  FILE *file = fopen(path, "rb");
  assert(file);
  char json[1024];
  size_t length = fread(json, 1, sizeof(json) - 1, file);
  assert(!ferror(file));
  fclose(file);
  json[length] = 0;
  cJSON *record = cJSON_Parse(json);
  assert(record);
  assert(!cJSON_GetObjectItemCaseSensitive(record, "phone"));
  assert(!cJSON_GetObjectItemCaseSensitive(record, "message"));
  assert(!cJSON_GetObjectItemCaseSensitive(record, "parent_alert_key"));
  cJSON_Delete(record);
}

int main(void) {
  const char *directory = "/tmp/bioems-sms-journal-test";
  const char *parent_key = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
  const char *recovery_key = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
  const char *unknown_parent_key = "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc";
  const char *unknown_recovery_key = "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd";
  const char *mismatch_recovery_key = "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee";
  const char *exhausted_recovery_key = "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff";
  const char *pending_parent_key = "1111111111111111111111111111111111111111111111111111111111111111";
  const char *pending_recovery_key = "2222222222222222222222222222222222222222222222222222222222222222";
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
  snprintf(path, sizeof(path), "%s/%s.json", directory, exhausted_recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, exhausted_recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.json", directory, pending_parent_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, pending_parent_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.json", directory, pending_recovery_key);
  unlink(path);
  snprintf(path, sizeof(path), "%s/%s.tmp", directory, pending_recovery_key);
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

  bioems_sms_journal_status_t status;
  assert(bioems_sms_journal_queue_recovery(
      recovery_key, parent_key, recipient, phone, recovery_message));
  assert(bioems_sms_journal_start(recovery_key));
  assert(bioems_sms_journal_finish(recovery_key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED));
  assert(bioems_sms_journal_queue(unknown_parent_key, recipient, phone, message));
  assert(bioems_sms_journal_start(unknown_parent_key));
  assert(bioems_sms_journal_finish(unknown_parent_key, BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN));
  assert(bioems_sms_journal_queue_recovery(
      unknown_recovery_key, unknown_parent_key, recipient, phone, recovery_message));
  assert(bioems_sms_journal_queue_recovery(
      mismatch_recovery_key, parent_key, other_recipient, phone, recovery_message));
  assert(bioems_sms_journal_queue_recovery(
      exhausted_recovery_key, parent_key, recipient, phone, recovery_message));
  for (int attempt = 0; attempt < 3; attempt++) {
    if (attempt > 0) assert(bioems_sms_journal_requeue(exhausted_recovery_key));
    assert(bioems_sms_journal_start(exhausted_recovery_key));
    assert(bioems_sms_journal_finish(exhausted_recovery_key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED));
  }
  assert(bioems_sms_journal_queue(pending_parent_key, recipient, phone, message));
  assert(bioems_sms_journal_queue_recovery(
      pending_recovery_key, pending_parent_key, recipient, phone, recovery_message));
  assert(bioems_sms_journal_start(pending_recovery_key));
  assert(bioems_sms_journal_finish(pending_recovery_key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED));
  bioems_sms_journal_recovery_job_t pending[3] = {0};
  size_t pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 3, &pending_count));
  assert(pending_count == 1); /* Recovery waits while its parent is still QUEUED. */
  assert(bioems_sms_journal_get_status(pending_recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
  assert(bioems_sms_journal_start(pending_parent_key));
  assert(bioems_sms_journal_finish(pending_parent_key, BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED));
  pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 3, &pending_count));
  assert(pending_count == 2); /* Parent acceptance releases the deferred recovery. */
  assert(bioems_sms_journal_get_status(recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);

  /* Simulate Main reboot: each pending recovery is revalidated against its parent. */
  assert(bioems_sms_journal_open());
  memset(pending, 0, sizeof(pending));
  pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 3, &pending_count));
  assert(bioems_sms_journal_get_status(unknown_recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_CANCELLED);
  assert_payload_scrubbed(directory, unknown_recovery_key);
  assert(bioems_sms_journal_get_status(mismatch_recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_CANCELLED);
  assert_payload_scrubbed(directory, mismatch_recovery_key);
  assert(bioems_sms_journal_get_status(exhausted_recovery_key, &status));
  assert(status == BIOEMS_SMS_JOURNAL_CANCELLED);
  assert_payload_scrubbed(directory, exhausted_recovery_key);
  assert(pending_count == 2); /* Only MODEM_ACCEPTED parents may replay. */
  bool found_original = false;
  bool found_deferred = false;
  for (size_t i = 0; i < pending_count; i++) {
    if (strcmp(pending[i].idempotency_key, recovery_key) == 0) {
      found_original = true;
      assert(strcmp(pending[i].parent_alert_key, parent_key) == 0);
      assert(strcmp(pending[i].recipient_uuid, recipient) == 0);
      assert(strcmp(pending[i].phone, phone) == 0);
      assert(strcmp(pending[i].message, recovery_message) == 0);
    }
    if (strcmp(pending[i].idempotency_key, pending_recovery_key) == 0)
      found_deferred = true;
  }
  assert(found_original && found_deferred);

  assert(bioems_sms_journal_requeue(recovery_key));
  assert(bioems_sms_journal_finish(recovery_key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED));
  pending_count = 0;
  assert(bioems_sms_journal_load_pending_recoveries(pending, 3, &pending_count));
  assert(pending_count == 2);

  /* A recovery idempotency key cannot be rebound to another parent alert. */
  assert(!bioems_sms_journal_queue_recovery(
      recovery_key, unknown_parent_key, recipient, phone, recovery_message));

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
  assert(*attempts == '1');
  *attempts = '2'; /* Valid JSON, stale integrity_sha256. */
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
