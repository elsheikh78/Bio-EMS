#include "sms_journal.h"
#include "cJSON.h"
#include "gsm_protocol.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mbedtls/sha256.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef SMS_JOURNAL_DIR
#define SMS_JOURNAL_DIR "/sdcard/biosms"
#endif
#define SMS_KEY_LENGTH 64
#define SMS_MESSAGE_MAX 160
#define SMS_JOURNAL_MAX_RECORDS 2048

static bool opened;
static unsigned record_count;
static SemaphoreHandle_t journal_mutex;

static bool journal_lock(void) {
  return journal_mutex && xSemaphoreTake(journal_mutex, portMAX_DELAY) == pdTRUE;
}
static void journal_unlock(void) { xSemaphoreGive(journal_mutex); }

static bool replace_string(cJSON *object, const char *key, const char *value) {
  cJSON *replacement = cJSON_CreateString(value);
  if (!replacement) return false;
  if (!cJSON_ReplaceItemInObject(object, key, replacement)) {
    cJSON_Delete(replacement);
    return false;
  }
  return true;
}

static bool valid_key(const char *key) {
  if (!key || strlen(key) != SMS_KEY_LENGTH) return false;
  for (size_t i = 0; i < SMS_KEY_LENGTH; i++)
    if (!((key[i] >= '0' && key[i] <= '9') || (key[i] >= 'a' && key[i] <= 'f'))) return false;
  return true;
}
static void path_for(char *path, size_t size, const char *key, bool temporary) {
  snprintf(path, size, "%s/%s.%s", SMS_JOURNAL_DIR, key, temporary ? "tmp" : "json");
}
static const char *status_name(bioems_sms_journal_status_t status) {
  switch (status) {
    case BIOEMS_SMS_JOURNAL_QUEUED: return "QUEUED";
    case BIOEMS_SMS_JOURNAL_SUBMITTING: return "SUBMITTING";
    case BIOEMS_SMS_JOURNAL_NOT_SUBMITTED: return "NOT_SUBMITTED";
    case BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN: return "SUBMISSION_UNKNOWN";
    case BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED: return "MODEM_ACCEPTED";
    case BIOEMS_SMS_JOURNAL_CANCELLED: return "CANCELLED";
  }
  return "SUBMISSION_UNKNOWN";
}
static bool status_known(const char *status) {
  return status && (!strcmp(status, "QUEUED") || !strcmp(status, "SUBMITTING") ||
      !strcmp(status, "NOT_SUBMITTED") || !strcmp(status, "SUBMISSION_UNKNOWN") ||
      !strcmp(status, "MODEM_ACCEPTED") || !strcmp(status, "CANCELLED"));
}
static bool calculate_integrity(const cJSON *record, char output[65]) {
  cJSON *copy = cJSON_Duplicate(record, true);
  if (!copy) return false;
  cJSON_DeleteItemFromObjectCaseSensitive(copy, "integrity_sha256");
  char *json = cJSON_PrintUnformatted(copy);
  cJSON_Delete(copy);
  if (!json) return false;
  unsigned char digest[32];
  int result = mbedtls_sha256((const unsigned char *)json, strlen(json), digest, 0);
  free(json);
  if (result != 0) return false;
  static const char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < sizeof(digest); i++) {
    output[i * 2] = hex[digest[i] >> 4];
    output[i * 2 + 1] = hex[digest[i] & 0x0f];
  }
  output[64] = 0;
  return true;
}
static bool record_valid(const cJSON *record, const char *key) {
  const cJSON *stored_integrity = cJSON_GetObjectItemCaseSensitive(record, "integrity_sha256");
  char expected_integrity[65];
  if (!cJSON_IsString(stored_integrity) || strlen(stored_integrity->valuestring) != 64 ||
      !calculate_integrity(record, expected_integrity) ||
      strcmp(stored_integrity->valuestring, expected_integrity) != 0) return false;
  const cJSON *stored_key = cJSON_GetObjectItemCaseSensitive(record, "idempotency_key");
  const cJSON *recipient = cJSON_GetObjectItemCaseSensitive(record, "recipient_uuid");
  const cJSON *phone = cJSON_GetObjectItemCaseSensitive(record, "phone");
  const cJSON *message = cJSON_GetObjectItemCaseSensitive(record, "message");
  const cJSON *parent = cJSON_GetObjectItemCaseSensitive(record, "parent_alert_key");
  const cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  const cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
  if (!cJSON_IsString(stored_key) || strcmp(stored_key->valuestring, key) ||
      !cJSON_IsString(recipient) || strlen(recipient->valuestring) != 36 ||
      !cJSON_IsString(status) || !status_known(status->valuestring) ||
      !cJSON_IsNumber(attempts) || attempts->valueint < 0 || attempts->valueint > 3 ||
      (parent && (!cJSON_IsString(parent) || !valid_key(parent->valuestring) ||
                  !strcmp(parent->valuestring, key)))) return false;
  bool has_phone = phone != NULL;
  bool has_message = message != NULL;
  if (has_phone != has_message) return false;
  if (has_phone && (!cJSON_IsString(phone) || !gsm_phone_valid(phone->valuestring) ||
                    !cJSON_IsString(message) || !gsm_message_valid(message->valuestring) ||
                    strlen(message->valuestring) > SMS_MESSAGE_MAX)) return false;
  bool payload_required = !strcmp(status->valuestring, "QUEUED") ||
      !strcmp(status->valuestring, "SUBMITTING") ||
      (!strcmp(status->valuestring, "NOT_SUBMITTED") && parent != NULL);
  return !payload_required || has_phone;
}
static bioems_sms_journal_status_t parse_status(const char *status) {
  if (!strcmp(status, "QUEUED")) return BIOEMS_SMS_JOURNAL_QUEUED;
  if (!strcmp(status, "SUBMITTING")) return BIOEMS_SMS_JOURNAL_SUBMITTING;
  if (!strcmp(status, "NOT_SUBMITTED")) return BIOEMS_SMS_JOURNAL_NOT_SUBMITTED;
  if (!strcmp(status, "MODEM_ACCEPTED")) return BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED;
  if (!strcmp(status, "CANCELLED")) return BIOEMS_SMS_JOURNAL_CANCELLED;
  return BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN;
}
static cJSON *read_record(const char *key) {
  char path[160];
  path_for(path, sizeof(path), key, false);
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char data[1024];
  size_t length = fread(data, 1, sizeof(data) - 1, file);
  bool complete = !ferror(file) && feof(file);
  fclose(file);
  if (!complete) return NULL;
  data[length] = 0;
  return cJSON_Parse(data);
}
static bool write_record(const char *key, const cJSON *record) {
  char path[160], temporary[160];
  path_for(path, sizeof(path), key, false);
  path_for(temporary, sizeof(temporary), key, true);
  char integrity[65];
  if (!calculate_integrity(record, integrity)) return false;
  cJSON *sealed = cJSON_Duplicate(record, true);
  if (!sealed) return false;
  cJSON_DeleteItemFromObjectCaseSensitive(sealed, "integrity_sha256");
  if (!cJSON_AddStringToObject(sealed, "integrity_sha256", integrity)) {
    cJSON_Delete(sealed);
    return false;
  }
  char *json = cJSON_PrintUnformatted(sealed);
  cJSON_Delete(sealed);
  if (!json) return false;
  FILE *file = fopen(temporary, "wb");
  bool ok = file && fwrite(json, 1, strlen(json), file) == strlen(json) &&
      fflush(file) == 0 && fsync(fileno(file)) == 0;
  if (file && fclose(file) != 0) ok = false;
  if (ok) ok = rename(temporary, path) == 0;
  if (!ok) unlink(temporary);
  free(json);
  return ok;
}
static bool set_status(cJSON *record, bioems_sms_journal_status_t status) {
  cJSON *status_value = cJSON_CreateString(status_name(status));
  cJSON *updated_value = cJSON_CreateNumber((double)esp_timer_get_time());
  if (!status_value || !updated_value) {
    cJSON_Delete(status_value);
    cJSON_Delete(updated_value);
    return false;
  }
  if (!cJSON_ReplaceItemInObject(record, "status", status_value)) {
    cJSON_Delete(status_value);
    cJSON_Delete(updated_value);
    return false;
  }
  if (!cJSON_ReplaceItemInObject(record, "updated_at_us", updated_value)) {
    cJSON_Delete(updated_value);
    return false;
  }
  const cJSON *parent = cJSON_GetObjectItemCaseSensitive(record, "parent_alert_key");
  if (status == BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED ||
      status == BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN ||
      status == BIOEMS_SMS_JOURNAL_CANCELLED ||
      (status == BIOEMS_SMS_JOURNAL_NOT_SUBMITTED && !cJSON_IsString(parent))) {
    cJSON_DeleteItemFromObjectCaseSensitive(record, "phone");
    cJSON_DeleteItemFromObjectCaseSensitive(record, "message");
  }
  if (status == BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED ||
      status == BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN ||
      status == BIOEMS_SMS_JOURNAL_CANCELLED) {
    cJSON_DeleteItemFromObjectCaseSensitive(record, "parent_alert_key");
  }
  return true;
}

bool journal_open_unlocked(void) {
  opened = false;
  record_count = 0;
  struct stat info;
  if (mkdir(SMS_JOURNAL_DIR, 0700) != 0 &&
      (stat(SMS_JOURNAL_DIR, &info) != 0 || !S_ISDIR(info.st_mode))) return false;
  DIR *directory = opendir(SMS_JOURNAL_DIR);
  if (!directory) return false;
  struct dirent *entry;
  while ((entry = readdir(directory))) {
    size_t length = strlen(entry->d_name);
    if (length != SMS_KEY_LENGTH + 5 || strcmp(entry->d_name + SMS_KEY_LENGTH, ".json")) continue;
    char key[SMS_KEY_LENGTH + 1];
    memcpy(key, entry->d_name, SMS_KEY_LENGTH);
    key[SMS_KEY_LENGTH] = 0;
    if (!valid_key(key)) continue;
    cJSON *record = read_record(key);
    cJSON *status = record ? cJSON_GetObjectItemCaseSensitive(record, "status") : NULL;
    if (!record || !cJSON_IsString(status) || !record_valid(record, key) ||
        ++record_count > SMS_JOURNAL_MAX_RECORDS) {
      cJSON_Delete(record);
      closedir(directory);
      record_count = 0;
      return false;
    }
    if (!strcmp(status->valuestring, "SUBMITTING") || !strcmp(status->valuestring, "QUEUED")) {
      if (!set_status(record, !strcmp(status->valuestring, "SUBMITTING")
                                  ? BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN
                                  : BIOEMS_SMS_JOURNAL_NOT_SUBMITTED) ||
          !write_record(key, record)) {
        cJSON_Delete(record);
        closedir(directory);
        return false;
      }
    }
    cJSON_Delete(record);
  }
  closedir(directory);
  opened = true;
  return true;
}

static bool queue_record(const char *key, const char *parent_alert_key,
                         const char *recipient_uuid, const char *phone, const char *message) {
  if (!opened || !valid_key(key) || !recipient_uuid || strlen(recipient_uuid) != 36 ||
      !gsm_phone_valid(phone) || !gsm_message_valid(message) || strlen(message) > SMS_MESSAGE_MAX ||
      (parent_alert_key && (!valid_key(parent_alert_key) || !strcmp(parent_alert_key, key))))
    return false;
  cJSON *record = read_record(key);
  if (!record) {
    char path[160];
    struct stat info;
    path_for(path, sizeof(path), key, false);
    if (stat(path, &info) == 0) return false;
  }
  if (record) {
    if (!record_valid(record, key)) { cJSON_Delete(record); return false; }
    cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
    cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
    cJSON *existing_recipient = cJSON_GetObjectItemCaseSensitive(record, "recipient_uuid");
    cJSON *existing_parent = cJSON_GetObjectItemCaseSensitive(record, "parent_alert_key");
    bool parent_matches = parent_alert_key
        ? cJSON_IsString(existing_parent) && !strcmp(existing_parent->valuestring, parent_alert_key)
        : existing_parent == NULL;
    if (!cJSON_IsString(status) || !cJSON_IsNumber(attempts) ||
        strcmp(status->valuestring, "NOT_SUBMITTED") != 0 || attempts->valueint >= 3 ||
        !cJSON_IsString(existing_recipient) || strcmp(existing_recipient->valuestring, recipient_uuid) ||
        !parent_matches) {
      cJSON_Delete(record);
      return false;
    }
    bool payload_updated = replace_string(record, "phone", phone) &&
        replace_string(record, "message", message);
    bool ok = payload_updated && set_status(record, BIOEMS_SMS_JOURNAL_QUEUED) &&
        write_record(key, record);
    cJSON_Delete(record);
    return ok;
  }
  if (record_count >= SMS_JOURNAL_MAX_RECORDS) return false;
  record = cJSON_CreateObject();
  if (!record) return false;
  bool built = cJSON_AddStringToObject(record, "idempotency_key", key) &&
      cJSON_AddStringToObject(record, "recipient_uuid", recipient_uuid) &&
      cJSON_AddStringToObject(record, "phone", phone) &&
      cJSON_AddStringToObject(record, "message", message) &&
      (!parent_alert_key || cJSON_AddStringToObject(record, "parent_alert_key", parent_alert_key)) &&
      cJSON_AddStringToObject(record, "status", "QUEUED") &&
      cJSON_AddNumberToObject(record, "attempts", 0) &&
      cJSON_AddNumberToObject(record, "updated_at_us", (double)esp_timer_get_time());
  bool ok = built && write_record(key, record);
  if (ok) record_count++;
  cJSON_Delete(record);
  return ok;
}
bool journal_queue_unlocked(const char *key, const char *recipient_uuid,
                             const char *phone, const char *message) {
  return queue_record(key, NULL, recipient_uuid, phone, message);
}
bool journal_queue_recovery_unlocked(const char *key, const char *parent_alert_key,
                                       const char *recipient_uuid, const char *phone,
                                       const char *message) {
  return queue_record(key, parent_alert_key, recipient_uuid, phone, message);
}
bool journal_start_unlocked(const char *key) {
  if (!opened || !valid_key(key)) return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
  bool valid = cJSON_IsString(status) && !strcmp(status->valuestring, "QUEUED") &&
      cJSON_IsNumber(attempts) && attempts->valueint < 3;
  if (valid) {
    int next_attempt = attempts->valueint + 1;
    cJSON *next_attempt_value = cJSON_CreateNumber(next_attempt);
    if (next_attempt_value) {
      if (cJSON_ReplaceItemInObject(record, "attempts", next_attempt_value))
        valid = set_status(record, BIOEMS_SMS_JOURNAL_SUBMITTING) && write_record(key, record);
      else
        cJSON_Delete(next_attempt_value);
    } else {
      valid = false;
    }
  }
  cJSON_Delete(record);
  return valid;
}

bool journal_finish_unlocked(const char *key, bioems_sms_journal_status_t status) {
  if (!opened || !valid_key(key) || status == BIOEMS_SMS_JOURNAL_QUEUED ||
      status == BIOEMS_SMS_JOURNAL_SUBMITTING)
    return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  const cJSON *current_status = cJSON_GetObjectItemCaseSensitive(record, "status");
  if (cJSON_IsString(current_status) && !strcmp(current_status->valuestring, "CANCELLED")) {
    cJSON_Delete(record);
    return true;
  }
  bool ok = set_status(record, status) && write_record(key, record);
  cJSON_Delete(record);
  return ok;
}
bool journal_get_status_unlocked(const char *key, bioems_sms_journal_status_t *status_out) {
  if (!opened || !valid_key(key) || !status_out) return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  bool ok = cJSON_IsString(status);
  if (ok) *status_out = parse_status(status->valuestring);
  cJSON_Delete(record);
  return ok;
}
bool journal_load_pending_recoveries_unlocked(bioems_sms_journal_recovery_job_t *jobs,
                                                size_t capacity, size_t *count_out) {
  if (!opened || !jobs || !capacity || !count_out) return false;
  *count_out = 0;
  DIR *directory = opendir(SMS_JOURNAL_DIR);
  if (!directory) return false;
  struct dirent *entry;
  while ((entry = readdir(directory))) {
    size_t length = strlen(entry->d_name);
    if (length != SMS_KEY_LENGTH + 5 || strcmp(entry->d_name + SMS_KEY_LENGTH, ".json")) continue;
    char key[SMS_KEY_LENGTH + 1];
    memcpy(key, entry->d_name, SMS_KEY_LENGTH);
    key[SMS_KEY_LENGTH] = 0;
    if (!valid_key(key)) continue;
    cJSON *record = read_record(key);
    if (!record || !record_valid(record, key)) {
      cJSON_Delete(record);
      closedir(directory);
      return false;
    }
    const cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
    const cJSON *parent = cJSON_GetObjectItemCaseSensitive(record, "parent_alert_key");
    const cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
    if (cJSON_IsString(status) && !strcmp(status->valuestring, "NOT_SUBMITTED") &&
        cJSON_IsString(parent)) {
      cJSON *parent_record = read_record(parent->valuestring);
      const cJSON *parent_status = parent_record
          ? cJSON_GetObjectItemCaseSensitive(parent_record, "status") : NULL;
      const cJSON *parent_recipient = parent_record
          ? cJSON_GetObjectItemCaseSensitive(parent_record, "recipient_uuid") : NULL;
      const cJSON *recipient = cJSON_GetObjectItemCaseSensitive(record, "recipient_uuid");
      bool parent_valid = parent_record && record_valid(parent_record, parent->valuestring) &&
          cJSON_IsString(parent_status) && cJSON_IsString(parent_recipient) &&
          cJSON_IsString(recipient) &&
          !strcmp(parent_recipient->valuestring, recipient->valuestring);
      bool parent_accepted = parent_valid && !strcmp(parent_status->valuestring, "MODEM_ACCEPTED");
      bool parent_pending = parent_valid &&
          (!strcmp(parent_status->valuestring, "QUEUED") ||
           !strcmp(parent_status->valuestring, "SUBMITTING"));
      bool attempts_available = cJSON_IsNumber(attempts) && attempts->valueint < 3;
      if (!attempts_available || (!parent_accepted && !parent_pending)) {
        if (!set_status(record, BIOEMS_SMS_JOURNAL_CANCELLED) || !write_record(key, record)) {
          cJSON_Delete(parent_record);
          cJSON_Delete(record);
          closedir(directory);
          return false;
        }
      } else if (parent_accepted && *count_out < capacity) {
        const cJSON *phone = cJSON_GetObjectItemCaseSensitive(record, "phone");
        const cJSON *message = cJSON_GetObjectItemCaseSensitive(record, "message");
        if (!cJSON_IsString(phone) || !cJSON_IsString(message)) {
          cJSON_Delete(parent_record);
          cJSON_Delete(record);
          closedir(directory);
          return false;
        }
        bioems_sms_journal_recovery_job_t *job = &jobs[(*count_out)++];
        snprintf(job->idempotency_key, sizeof(job->idempotency_key), "%s", key);
        snprintf(job->parent_alert_key, sizeof(job->parent_alert_key), "%s", parent->valuestring);
        snprintf(job->recipient_uuid, sizeof(job->recipient_uuid), "%s", recipient->valuestring);
        snprintf(job->phone, sizeof(job->phone), "%s", phone->valuestring);
        snprintf(job->message, sizeof(job->message), "%s", message->valuestring);
      }
      cJSON_Delete(parent_record);
    }
    cJSON_Delete(record);
    if (*count_out >= capacity) break;
  }
  closedir(directory);
  return true;
}
bool journal_requeue_unlocked(const char *key) {
  if (!opened || !valid_key(key)) return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  const cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  const cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
  bool valid = cJSON_IsString(status) && !strcmp(status->valuestring, "NOT_SUBMITTED") &&
      cJSON_IsNumber(attempts) && attempts->valueint < 3;
  if (valid) {
    valid = set_status(record, BIOEMS_SMS_JOURNAL_QUEUED) && write_record(key, record);
  }
  cJSON_Delete(record);
  return valid;
}
bool journal_cancel_pending_recoveries_unlocked(void) {
  if (!opened) return false;
  DIR *directory = opendir(SMS_JOURNAL_DIR);
  if (!directory) return false;
  struct dirent *entry;
  while ((entry = readdir(directory))) {
    size_t length = strlen(entry->d_name);
    if (length != SMS_KEY_LENGTH + 5 || strcmp(entry->d_name + SMS_KEY_LENGTH, ".json")) continue;
    char key[SMS_KEY_LENGTH + 1];
    memcpy(key, entry->d_name, SMS_KEY_LENGTH);
    key[SMS_KEY_LENGTH] = 0;
    if (!valid_key(key)) continue;
    cJSON *record = read_record(key);
    if (!record || !record_valid(record, key)) {
      cJSON_Delete(record);
      closedir(directory);
      return false;
    }
    const cJSON *parent = cJSON_GetObjectItemCaseSensitive(record, "parent_alert_key");
    const cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
    if (cJSON_IsString(parent) && cJSON_IsString(status) &&
        (!strcmp(status->valuestring, "QUEUED") || !strcmp(status->valuestring, "NOT_SUBMITTED"))) {
      cJSON_DeleteItemFromObjectCaseSensitive(record, "parent_alert_key");
      if (!set_status(record, BIOEMS_SMS_JOURNAL_CANCELLED) || !write_record(key, record)) {
        cJSON_Delete(record);
        closedir(directory);
        return false;
      }
    }
    cJSON_Delete(record);
  }
  closedir(directory);
  return true;
}

bool journal_ready_unlocked(void) { return opened; }
unsigned journal_count_unlocked(void) { return opened ? record_count : 0; }
unsigned journal_capacity_unlocked(void) { return SMS_JOURNAL_MAX_RECORDS; }

bool bioems_sms_journal_open(void) {
  if (!journal_mutex) {
    journal_mutex = xSemaphoreCreateMutex();
    if (!journal_mutex) return false;
  }
  if (!journal_lock()) return false;
  bool result = journal_open_unlocked();
  journal_unlock();
  return result;
}
bool bioems_sms_journal_queue(const char *key, const char *recipient_uuid,
                              const char *phone, const char *message) {
  if (!journal_lock()) return false;
  bool result = journal_queue_unlocked(key, recipient_uuid, phone, message);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_queue_recovery(const char *key, const char *parent_alert_key,
                                       const char *recipient_uuid, const char *phone,
                                       const char *message) {
  if (!journal_lock()) return false;
  bool result = journal_queue_recovery_unlocked(key, parent_alert_key, recipient_uuid, phone, message);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_start(const char *key) {
  if (!journal_lock()) return false;
  bool result = journal_start_unlocked(key);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_finish(const char *key, bioems_sms_journal_status_t status) {
  if (!journal_lock()) return false;
  bool result = journal_finish_unlocked(key, status);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_get_status(const char *key, bioems_sms_journal_status_t *status) {
  if (!journal_lock()) return false;
  bool result = journal_get_status_unlocked(key, status);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_load_pending_recoveries(bioems_sms_journal_recovery_job_t *jobs,
                                                size_t capacity, size_t *count_out) {
  if (!journal_lock()) return false;
  bool result = journal_load_pending_recoveries_unlocked(jobs, capacity, count_out);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_requeue(const char *key) {
  if (!journal_lock()) return false;
  bool result = journal_requeue_unlocked(key);
  journal_unlock();
  return result;
}
bool bioems_sms_journal_cancel_pending_recoveries(void) {
  if (!journal_lock()) return false;
  bool result = journal_cancel_pending_recoveries_unlocked();
  journal_unlock();
  return result;
}
bool bioems_sms_journal_ready(void) {
  if (!journal_lock()) return false;
  bool result = journal_ready_unlocked();
  journal_unlock();
  return result;
}
unsigned bioems_sms_journal_count(void) {
  if (!journal_lock()) return 0;
  unsigned result = journal_count_unlocked();
  journal_unlock();
  return result;
}
unsigned bioems_sms_journal_capacity(void) { return journal_capacity_unlocked(); }
