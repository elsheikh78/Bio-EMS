#include "sms_journal.h"
#include "cJSON.h"
#include "gsm_protocol.h"
#include "esp_timer.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SMS_JOURNAL_DIR "/sdcard/biosms"
#define SMS_KEY_LENGTH 64
#define SMS_MESSAGE_MAX 160
#define SMS_JOURNAL_MAX_RECORDS 2048

static bool opened;
static unsigned record_count;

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
  }
  return "SUBMISSION_UNKNOWN";
}
static bool status_known(const char *status) {
  return status && (!strcmp(status, "QUEUED") || !strcmp(status, "SUBMITTING") ||
      !strcmp(status, "NOT_SUBMITTED") || !strcmp(status, "SUBMISSION_UNKNOWN") ||
      !strcmp(status, "MODEM_ACCEPTED"));
}
static bool record_valid(const cJSON *record, const char *key) {
  const cJSON *stored_key = cJSON_GetObjectItemCaseSensitive(record, "idempotency_key");
  const cJSON *recipient = cJSON_GetObjectItemCaseSensitive(record, "recipient_uuid");
  const cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  const cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
  return cJSON_IsString(stored_key) && !strcmp(stored_key->valuestring, key) &&
      cJSON_IsString(recipient) && strlen(recipient->valuestring) == 36 &&
      cJSON_IsString(status) && status_known(status->valuestring) &&
      cJSON_IsNumber(attempts) && attempts->valueint >= 0 && attempts->valueint <= 3;
}
static bioems_sms_journal_status_t parse_status(const char *status) {
  if (!strcmp(status, "QUEUED")) return BIOEMS_SMS_JOURNAL_QUEUED;
  if (!strcmp(status, "SUBMITTING")) return BIOEMS_SMS_JOURNAL_SUBMITTING;
  if (!strcmp(status, "NOT_SUBMITTED")) return BIOEMS_SMS_JOURNAL_NOT_SUBMITTED;
  if (!strcmp(status, "MODEM_ACCEPTED")) return BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED;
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
  char *json = cJSON_PrintUnformatted(record);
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
  cJSON_ReplaceItemInObject(record, "status", cJSON_CreateString(status_name(status)));
  cJSON_ReplaceItemInObject(record, "updated_at_us",
                            cJSON_CreateNumber((double)esp_timer_get_time()));
  return true;
}

bool bioems_sms_journal_open(void) {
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
      set_status(record, !strcmp(status->valuestring, "SUBMITTING")
                             ? BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN
                             : BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
      if (!write_record(key, record)) {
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

bool bioems_sms_journal_queue(const char *key, const char *recipient_uuid,
                             const char *phone, const char *message) {
  if (!opened || !valid_key(key) || !recipient_uuid || strlen(recipient_uuid) != 36 ||
      !gsm_phone_valid(phone) || !gsm_message_valid(message) || strlen(message) > SMS_MESSAGE_MAX)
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
    if (!cJSON_IsString(status) || !cJSON_IsNumber(attempts) ||
        strcmp(status->valuestring, "NOT_SUBMITTED") != 0 || attempts->valueint >= 3 ||
        !cJSON_IsString(existing_recipient) || strcmp(existing_recipient->valuestring, recipient_uuid)) {
      cJSON_Delete(record);
      return false;
    }
    set_status(record, BIOEMS_SMS_JOURNAL_QUEUED);
    bool ok = write_record(key, record);
    cJSON_Delete(record);
    return ok;
  }
  if (record_count >= SMS_JOURNAL_MAX_RECORDS) return false;
  record = cJSON_CreateObject();
  if (!record) return false;
  cJSON_AddStringToObject(record, "idempotency_key", key);
  cJSON_AddStringToObject(record, "recipient_uuid", recipient_uuid);
  cJSON_AddStringToObject(record, "status", "QUEUED");
  cJSON_AddNumberToObject(record, "attempts", 0);
  cJSON_AddNumberToObject(record, "updated_at_us", (double)esp_timer_get_time());
  bool ok = write_record(key, record);
  if (ok) record_count++;
  cJSON_Delete(record);
  return ok;
}

bool bioems_sms_journal_start(const char *key) {
  if (!opened || !valid_key(key)) return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  cJSON *attempts = cJSON_GetObjectItemCaseSensitive(record, "attempts");
  bool valid = cJSON_IsString(status) && !strcmp(status->valuestring, "QUEUED") &&
      cJSON_IsNumber(attempts) && attempts->valueint < 3;
  if (valid) {
    int next_attempt = attempts->valueint + 1;
    cJSON_ReplaceItemInObject(record, "attempts", cJSON_CreateNumber(next_attempt));
    set_status(record, BIOEMS_SMS_JOURNAL_SUBMITTING);
    valid = write_record(key, record);
  }
  cJSON_Delete(record);
  return valid;
}

bool bioems_sms_journal_finish(const char *key, bioems_sms_journal_status_t status) {
  if (!opened || !valid_key(key) || status == BIOEMS_SMS_JOURNAL_QUEUED ||
      status == BIOEMS_SMS_JOURNAL_SUBMITTING) return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  set_status(record, status);
  bool ok = write_record(key, record);
  cJSON_Delete(record);
  return ok;
}
bool bioems_sms_journal_get_status(const char *key, bioems_sms_journal_status_t *status_out) {
  if (!opened || !valid_key(key) || !status_out) return false;
  cJSON *record = read_record(key);
  if (!record || !record_valid(record, key)) { cJSON_Delete(record); return false; }
  cJSON *status = cJSON_GetObjectItemCaseSensitive(record, "status");
  bool ok = cJSON_IsString(status);
  if (ok) *status_out = parse_status(status->valuestring);
  cJSON_Delete(record);
  return ok;
}
bool bioems_sms_journal_ready(void) { return opened; }
unsigned bioems_sms_journal_count(void) { return opened ? record_count : 0; }
unsigned bioems_sms_journal_capacity(void) { return SMS_JOURNAL_MAX_RECORDS; }
