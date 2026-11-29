#include "offline_alarm_config.h"
#include "gsm_protocol.h"
#include "mbedtls/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CONFIG_PATH "/sdcard/bioems_alarm_config.json"
#define CONFIG_PART_PATH "/sdcard/bioems_alarm_config.part"
#define CONFIG_NEW_PATH "/sdcard/bioems_alarm_config.new"
#define CONFIG_MAX_BYTES 24000
#define CONFIG_MAX_SENSORS 16
#define CONFIG_MAX_TARGETS 20
#define CONFIG_MAX_STEPS 20

static char expected_site_uuid[37];
static char expected_device_id[101];
static cJSON *active_bundle;
static unsigned active_version;
static char active_checksum[65];
static FILE *part_file;
static size_t part_offset, part_total;
static unsigned part_version;
static char part_checksum[65];
static bool initialized;

static bool string_value(const cJSON *object, const char *key, const char **value) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
  if (!cJSON_IsString(item) || !item->valuestring || !item->valuestring[0]) return false;
  *value = item->valuestring;
  return true;
}
static bool number_value(const cJSON *object, const char *key, unsigned *value) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
  if (!cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble != item->valueint) return false;
  *value = (unsigned)item->valueint;
  return true;
}
static bool hash_matches(const char *data, const char *expected) {
  unsigned char digest[32];
  char actual[65];
  static const char hex[] = "0123456789abcdef";
  if (mbedtls_sha256((const unsigned char *)data, strlen(data), digest, 0)) return false;
  for (int i = 0; i < 32; i++) {
    actual[i * 2] = hex[digest[i] >> 4];
    actual[i * 2 + 1] = hex[digest[i] & 15];
  }
  actual[64] = 0;
  return strlen(expected) == 64 && !strcmp(actual, expected);
}
static bool validate_bundle(const cJSON *bundle) {
  const char *site_uuid, *device_id;
  unsigned contract = 0, version = 0;
  const cJSON *sensors = cJSON_GetObjectItemCaseSensitive(bundle, "sensors");
  const cJSON *failover = cJSON_GetObjectItemCaseSensitive(bundle, "sms_failover");
  const cJSON *targets = cJSON_GetObjectItemCaseSensitive(bundle, "sms_targets");
  const cJSON *steps = cJSON_GetObjectItemCaseSensitive(bundle, "critical_escalation_steps");
  if (!number_value(bundle, "contract_version", &contract) || contract != 1 ||
      !number_value(bundle, "config_version", &version) || !version ||
      !string_value(bundle, "site_uuid", &site_uuid) || strcmp(site_uuid, expected_site_uuid) ||
      !string_value(bundle, "device_id", &device_id) || strcmp(device_id, expected_device_id) ||
      !cJSON_IsArray(sensors) ||
      cJSON_GetArraySize(sensors) > CONFIG_MAX_SENSORS ||
      !cJSON_IsObject(failover) || !cJSON_IsBool(cJSON_GetObjectItem(failover, "enabled")) ||
      !number_value(failover, "primary_unavailable_after_seconds", &contract) || !contract ||
      !cJSON_IsArray(targets) || cJSON_GetArraySize(targets) > CONFIG_MAX_TARGETS ||
      !cJSON_IsArray(steps) || cJSON_GetArraySize(steps) > CONFIG_MAX_STEPS)
    return false;
  bool channels[CONFIG_MAX_SENSORS + 1] = {0};
  unsigned warning_threshold_count = 0, critical_threshold_count = 0;
  const cJSON *sensor = NULL;
  cJSON_ArrayForEach(sensor, sensors) {
    unsigned channel = 0, critical_delay = 0;
    const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(sensor, "enabled");
    const cJSON *low = cJSON_GetObjectItemCaseSensitive(sensor, "alarm_low");
    const cJSON *high = cJSON_GetObjectItemCaseSensitive(sensor, "alarm_high");
    const cJSON *warning_low = cJSON_GetObjectItemCaseSensitive(sensor, "warning_low");
    const cJSON *warning_high = cJSON_GetObjectItemCaseSensitive(sensor, "warning_high");
    if (!string_value(sensor, "device_id", &device_id) || strcmp(device_id, expected_device_id) ||
        !number_value(sensor, "channel", &channel) || channel < 1 || channel > CONFIG_MAX_SENSORS ||
        channels[channel] || !cJSON_IsTrue(enabled) ||
        (!cJSON_IsNumber(low) && !cJSON_IsNull(low)) ||
        (!cJSON_IsNumber(high) && !cJSON_IsNull(high)) ||
        (!cJSON_IsNumber(warning_low) && !cJSON_IsNull(warning_low)) ||
        (!cJSON_IsNumber(warning_high) && !cJSON_IsNull(warning_high)) ||
        (cJSON_IsNull(low) && cJSON_IsNull(high) &&
         cJSON_IsNull(warning_low) && cJSON_IsNull(warning_high)) ||
        (cJSON_IsNumber(low) && cJSON_IsNumber(high) && low->valuedouble >= high->valuedouble) ||
        (cJSON_IsNumber(low) && cJSON_IsNumber(warning_low) && low->valuedouble >= warning_low->valuedouble) ||
        (cJSON_IsNumber(warning_high) && cJSON_IsNumber(high) && warning_high->valuedouble >= high->valuedouble) ||
        (cJSON_IsNumber(warning_low) && cJSON_IsNumber(warning_high) && warning_low->valuedouble >= warning_high->valuedouble) ||
        (cJSON_IsNumber(low) && cJSON_IsNumber(warning_high) && low->valuedouble >= warning_high->valuedouble) ||
        (cJSON_IsNumber(warning_low) && cJSON_IsNumber(high) && warning_low->valuedouble >= high->valuedouble) ||
        !number_value(sensor, "critical_delay_seconds", &critical_delay) || critical_delay > 86400)
      return false;
    channels[channel] = true;
    if (cJSON_IsNumber(low) || cJSON_IsNumber(high)) critical_threshold_count++;
    if (cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(sensor, "warning_low")) ||
        cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(sensor, "warning_high")))
      warning_threshold_count++;
    const cJSON *warning_delay = cJSON_GetObjectItemCaseSensitive(sensor, "warning_delay_seconds");
    if (warning_delay && (!cJSON_IsNumber(warning_delay) || warning_delay->valueint < 0 ||
                          warning_delay->valuedouble != warning_delay->valueint ||
                          warning_delay->valueint > 86400)) return false;
  }
  unsigned warning_target_count = 0, critical_target_count = 0;
  const cJSON *target = NULL;
  cJSON_ArrayForEach(target, targets) {
    const char *phone, *recipient;
    const cJSON *severities = cJSON_GetObjectItemCaseSensitive(target, "eligible_severities");
    if (!string_value(target, "recipient_uuid", &recipient) ||
        !string_value(target, "sms_address", &phone) || !gsm_phone_valid(phone) ||
        !cJSON_IsArray(severities) || cJSON_GetArraySize(severities) < 1 ||
        cJSON_GetArraySize(severities) > 2) return false;
    bool warning = false, critical = false;
    const cJSON *severity = NULL;
    cJSON_ArrayForEach(severity, severities) {
      if (cJSON_IsString(severity) && !strcmp(severity->valuestring, "WARNING")) warning = true;
      else if (cJSON_IsString(severity) && !strcmp(severity->valuestring, "CRITICAL")) critical = true;
      else return false;
    }
    if (!warning && !critical) return false;
    if (warning) warning_target_count++;
    if (critical) critical_target_count++;
  }
  unsigned previous_delay = 0, position = 0;
  const cJSON *step = NULL;
  cJSON_ArrayForEach(step, steps) {
    unsigned current_position = 0, delay = 0;
    const char *recipient;
    if (!number_value(step, "position", &current_position) || current_position != ++position ||
        !number_value(step, "delay_seconds", &delay) || (position > 1 && delay < previous_delay) ||
        !string_value(step, "recipient_uuid", &recipient)) return false;
    bool found = false;
    cJSON_ArrayForEach(target, targets) {
      const char *target_uuid = NULL;
      if (string_value(target, "recipient_uuid", &target_uuid) && !strcmp(target_uuid, recipient)) {
        const cJSON *severities = cJSON_GetObjectItemCaseSensitive(target, "eligible_severities");
        const cJSON *severity = NULL;
        cJSON_ArrayForEach(severity, severities)
          if (cJSON_IsString(severity) && !strcmp(severity->valuestring, "CRITICAL")) found = true;
      }
    }
    if (!found) return false;
    previous_delay = delay;
  }
  if (cJSON_IsTrue(cJSON_GetObjectItem(failover, "enabled")) &&
      (cJSON_GetArraySize(sensors) == 0 || cJSON_GetArraySize(targets) == 0 ||
       (warning_threshold_count == 0 && critical_threshold_count == 0) ||
       (warning_threshold_count > 0 && warning_target_count == 0) ||
       (critical_threshold_count > 0 &&
        (cJSON_GetArraySize(steps) == 0 || critical_target_count == 0)))) return false;
  return true;
}
static bool load_active(void) {
  FILE *file = fopen(CONFIG_PATH, "rb");
  if (!file) return false;
  if (fseek(file, 0, SEEK_END) != 0) { fclose(file); return false; }
  long length = ftell(file);
  if (length <= 0 || length > CONFIG_MAX_BYTES + 4096 || fseek(file, 0, SEEK_SET) != 0) {
    fclose(file); return false;
  }
  char *data = malloc((size_t)length + 1);
  if (!data) { fclose(file); return false; }
  size_t read = fread(data, 1, (size_t)length, file);
  fclose(file);
  data[read] = 0;
  cJSON *wrapper = read == (size_t)length ? cJSON_Parse(data) : NULL;
  free(data);
  const char *site_uuid = NULL, *checksum = NULL, *bundle_json = NULL;
  unsigned version = 0;
  bool valid = wrapper && string_value(wrapper, "site_uuid", &site_uuid) &&
      !strcmp(site_uuid, expected_site_uuid) && string_value(wrapper, "checksum_sha256", &checksum) &&
      string_value(wrapper, "bundle_json", &bundle_json) &&
      number_value(wrapper, "config_version", &version) && version &&
      hash_matches(bundle_json, checksum);
  cJSON *bundle = valid ? cJSON_Parse(bundle_json) : NULL;
  unsigned bundle_version = 0;
  valid = valid && bundle && validate_bundle(bundle) &&
      number_value(bundle, "config_version", &bundle_version) && bundle_version == version;
  if (valid) {
    cJSON_Delete(active_bundle);
    active_bundle = bundle;
    active_version = version;
    strlcpy(active_checksum, checksum, sizeof(active_checksum));
  } else cJSON_Delete(bundle);
  cJSON_Delete(wrapper);
  return valid;
}
bool bioems_alarm_config_init(const char *site_uuid, const char *device_id) {
  if (!site_uuid || strlen(site_uuid) != 36 || !device_id || !device_id[0] ||
      strlen(device_id) >= sizeof(expected_device_id)) return false;
  if (initialized && !strcmp(expected_site_uuid, site_uuid) &&
      !strcmp(expected_device_id, device_id)) return active_bundle != NULL;
  bioems_alarm_config_reset_transfer();
  cJSON_Delete(active_bundle);
  active_bundle = NULL;
  active_version = 0;
  active_checksum[0] = 0;
  strlcpy(expected_site_uuid, site_uuid, sizeof(expected_site_uuid));
  strlcpy(expected_device_id, device_id, sizeof(expected_device_id));
  initialized = true;
  return load_active();
}
void bioems_alarm_config_clear(void) {
  bioems_alarm_config_reset_transfer();
  unlink(CONFIG_PATH);
  unlink(CONFIG_NEW_PATH);
  cJSON_Delete(active_bundle);
  active_bundle = NULL;
  active_version = 0;
  active_checksum[0] = 0;
  expected_site_uuid[0] = 0;
  expected_device_id[0] = 0;
  initialized = false;
}
void bioems_alarm_config_reset_transfer(void) {
  if (part_file) fclose(part_file);
  part_file = NULL;
  part_offset = part_total = 0;
  part_version = 0;
  part_checksum[0] = 0;
  unlink(CONFIG_PART_PATH);
}
size_t bioems_alarm_config_next_offset(void) { return part_offset; }
bioems_config_chunk_result_t bioems_alarm_config_accept_chunk(const cJSON *chunk) {
  if (!cJSON_IsObject(chunk)) return BIOEMS_CONFIG_CHUNK_REJECTED;
  const cJSON *available = cJSON_GetObjectItemCaseSensitive(chunk, "available");
  if (cJSON_IsFalse(available)) {
    bioems_alarm_config_reset_transfer();
    return BIOEMS_CONFIG_CHUNK_COMPLETE;
  }
  const char *checksum = NULL, *data = NULL;
  unsigned version = 0, total = 0, offset = 0;
  const cJSON *done = cJSON_GetObjectItemCaseSensitive(chunk, "done");
  if (!cJSON_IsTrue(available) || !string_value(chunk, "checksum_sha256", &checksum) ||
      strlen(checksum) != 64 || !string_value(chunk, "data", &data) ||
      !number_value(chunk, "config_version", &version) || !version ||
      !number_value(chunk, "total_bytes", &total) || !total || total > CONFIG_MAX_BYTES ||
      !number_value(chunk, "offset", &offset) || !cJSON_IsBool(done)) return BIOEMS_CONFIG_CHUNK_REJECTED;
  if (offset == 0) {
    if (version == active_version && !strcmp(checksum, active_checksum)) {
      bioems_alarm_config_reset_transfer();
      return BIOEMS_CONFIG_CHUNK_COMPLETE;
    }
    if (version <= active_version) return BIOEMS_CONFIG_CHUNK_REJECTED;
    bioems_alarm_config_reset_transfer();
    part_file = fopen(CONFIG_PART_PATH, "wb");
    if (!part_file) return BIOEMS_CONFIG_CHUNK_REJECTED;
    part_version = version;
    part_total = total;
    strlcpy(part_checksum, checksum, sizeof(part_checksum));
  }
  if (!part_file || version != part_version || total != part_total ||
      strcmp(checksum, part_checksum) || offset != part_offset ||
      strlen(data) > part_total - part_offset ||
      fwrite(data, 1, strlen(data), part_file) != strlen(data)) {
    bioems_alarm_config_reset_transfer();
    return BIOEMS_CONFIG_CHUNK_REJECTED;
  }
  part_offset += strlen(data);
  if (!cJSON_IsTrue(done)) return BIOEMS_CONFIG_CHUNK_MORE;
  bool part_ok = part_offset == part_total && fflush(part_file) == 0 &&
      fsync(fileno(part_file)) == 0;
  if (fclose(part_file) != 0) part_ok = false;
  part_file = NULL;
  if (!part_ok) {
    bioems_alarm_config_reset_transfer();
    return BIOEMS_CONFIG_CHUNK_REJECTED;
  }
  FILE *file = fopen(CONFIG_PART_PATH, "rb");
  char *bundle_json = malloc(part_total + 1);
  if (!file || !bundle_json) {
    if (file) fclose(file);
    free(bundle_json);
    bioems_alarm_config_reset_transfer();
    return BIOEMS_CONFIG_CHUNK_REJECTED;
  }
  size_t read = fread(bundle_json, 1, part_total, file);
  fclose(file);
  bundle_json[read] = 0;
  cJSON *bundle = read == part_total && hash_matches(bundle_json, part_checksum)
      ? cJSON_Parse(bundle_json) : NULL;
  const cJSON *bundle_version = bundle ? cJSON_GetObjectItemCaseSensitive(bundle, "config_version") : NULL;
  const cJSON *bundle_site = bundle ? cJSON_GetObjectItemCaseSensitive(bundle, "site_uuid") : NULL;
  bool valid = bundle && validate_bundle(bundle) && cJSON_IsNumber(bundle_version) &&
      bundle_version->valueint == (int)part_version && cJSON_IsString(bundle_site) &&
      !strcmp(bundle_site->valuestring, expected_site_uuid);
  if (valid) {
    cJSON *wrapper = cJSON_CreateObject();
    cJSON_AddStringToObject(wrapper, "site_uuid", expected_site_uuid);
    cJSON_AddNumberToObject(wrapper, "config_version", part_version);
    cJSON_AddStringToObject(wrapper, "checksum_sha256", part_checksum);
    cJSON_AddStringToObject(wrapper, "bundle_json", bundle_json);
    char *serialized = cJSON_PrintUnformatted(wrapper);
    FILE *out = serialized ? fopen(CONFIG_NEW_PATH, "wb") : NULL;
    if (out) {
      valid = fwrite(serialized, 1, strlen(serialized), out) == strlen(serialized) &&
        fflush(out) == 0 && fsync(fileno(out)) == 0;
      if (fclose(out) != 0) valid = false;
      if (valid) valid = rename(CONFIG_NEW_PATH, CONFIG_PATH) == 0;
    } else valid = false;
    free(serialized);
    cJSON_Delete(wrapper);
  }
  cJSON_Delete(bundle);
  free(bundle_json);
  bioems_alarm_config_reset_transfer();
  if (!valid) return BIOEMS_CONFIG_CHUNK_REJECTED;
  return load_active() ? BIOEMS_CONFIG_CHUNK_COMPLETE : BIOEMS_CONFIG_CHUNK_REJECTED;
}
bool bioems_alarm_config_ready(void) { return active_bundle != NULL; }
const cJSON *bioems_alarm_config_bundle(void) { return active_bundle; }
unsigned bioems_alarm_config_version(void) { return active_version; }
const char *bioems_alarm_config_checksum(void) { return active_checksum; }
