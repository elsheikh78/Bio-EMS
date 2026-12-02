#include "offline_alarm_engine.h"
#include "offline_alarm_config.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <stdio.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef BIOEMS_ALARM_STATE_DIR
#define BIOEMS_ALARM_STATE_DIR "/sdcard/biosms"
#endif
#define ALARM_STATE_PATH BIOEMS_ALARM_STATE_DIR "/alarm_state.json"
#define ALARM_STATE_TEMP BIOEMS_ALARM_STATE_DIR "/alarm_state.tmp"
#define ALARM_CHANNELS 16

typedef struct {
  bool active;
  bool pending;
  char condition[32];
  char sensor_uuid[37];
  char event_id[33];
  int64_t pending_since_us;
  int64_t active_since_us;
  int64_t activated_at_epoch;
  double last_value;
} alarm_state_t;

static alarm_state_t states[ALARM_CHANNELS + 1];
static unsigned active_config_version;
static bool initialized;
static bool state_storage_ready;
static int64_t last_state_write_error_log_us;

static bool number_or_null(const cJSON *object, const char *key, double *value) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
  if (cJSON_IsNumber(item)) {
    *value = item->valuedouble;
    return true;
  }
  return false;
}
static unsigned delay_for(const cJSON *sensor, bool critical) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(
      sensor, critical ? "critical_delay_seconds" : "warning_delay_seconds");
  return cJSON_IsNumber(item) && item->valueint >= 0 ? (unsigned)item->valueint : 0;
}
static void make_event_id(char output[33]) {
  uint32_t random[4];
  esp_fill_random(random, sizeof(random));
  snprintf(output, 33, "%08lx%08lx%08lx%08lx", (unsigned long)random[0],
           (unsigned long)random[1], (unsigned long)random[2], (unsigned long)random[3]);
}
static bool save_states(void) {
  cJSON *root = cJSON_CreateObject();
  if (!root) { state_storage_ready = false; return false; }
  cJSON_AddNumberToObject(root, "config_version", active_config_version);
  const cJSON *bundle = bioems_alarm_config_bundle();
  const cJSON *site_uuid = cJSON_GetObjectItemCaseSensitive(bundle, "site_uuid");
  const cJSON *device_id = cJSON_GetObjectItemCaseSensitive(bundle, "device_id");
  if (cJSON_IsString(site_uuid)) cJSON_AddStringToObject(root, "site_uuid", site_uuid->valuestring);
  if (cJSON_IsString(device_id)) cJSON_AddStringToObject(root, "device_id", device_id->valuestring);
  cJSON *alarms = cJSON_AddArrayToObject(root, "active_alarms");
  if (!alarms) { cJSON_Delete(root); state_storage_ready = false; return false; }
  for (unsigned channel = 1; channel <= ALARM_CHANNELS; channel++) {
    const alarm_state_t *state = &states[channel];
    if (!state->active) continue;
    cJSON *item = cJSON_CreateObject();
    if (!item) { cJSON_Delete(root); state_storage_ready = false; return false; }
    cJSON_AddNumberToObject(item, "channel", channel);
    cJSON_AddStringToObject(item, "condition", state->condition);
    cJSON_AddStringToObject(item, "sensor_uuid", state->sensor_uuid);
    cJSON_AddStringToObject(item, "event_id", state->event_id);
    cJSON_AddNumberToObject(item, "activated_at_epoch", (double)state->activated_at_epoch);
    cJSON_AddNumberToObject(item, "last_value", state->last_value);
    cJSON_AddItemToArray(alarms, item);
  }
  char *json = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  FILE *file = json ? fopen(ALARM_STATE_TEMP, "wb") : NULL;
  bool ok = file && fwrite(json, 1, strlen(json), file) == strlen(json) &&
      fflush(file) == 0 && fsync(fileno(file)) == 0;
  if (file && fclose(file) != 0) ok = false;
  if (ok) ok = rename(ALARM_STATE_TEMP, ALARM_STATE_PATH) == 0;
  if (!ok) unlink(ALARM_STATE_TEMP);
  free(json);
  state_storage_ready = ok;
  if (!ok) {
    int64_t log_now = esp_timer_get_time();
    if (!last_state_write_error_log_us || log_now - last_state_write_error_log_us >= 60000000) {
      ESP_LOGE("bioems_alarm", "ALARM_STATE_WRITE_FAILED: local SMS failover disabled until SD recovers");
      last_state_write_error_log_us = log_now;
    }
  } else {
    last_state_write_error_log_us = 0;
  }
  return ok;
}
static bool restore_states(void) {
  FILE *file = fopen(ALARM_STATE_PATH, "rb");
  if (!file) return errno == ENOENT;
  char json[4096];
  size_t length = fread(json, 1, sizeof(json) - 1, file);
  bool complete = !ferror(file) && feof(file);
  fclose(file);
  if (!complete) return false;
  json[length] = 0;
  cJSON *root = cJSON_Parse(json);
  const cJSON *version = root ? cJSON_GetObjectItemCaseSensitive(root, "config_version") : NULL;
  const cJSON *saved_site = root ? cJSON_GetObjectItemCaseSensitive(root, "site_uuid") : NULL;
  const cJSON *saved_device = root ? cJSON_GetObjectItemCaseSensitive(root, "device_id") : NULL;
  const cJSON *alarms = root ? cJSON_GetObjectItemCaseSensitive(root, "active_alarms") : NULL;
  const cJSON *bundle = bioems_alarm_config_bundle();
  const cJSON *current_site = cJSON_GetObjectItemCaseSensitive(bundle, "site_uuid");
  const cJSON *current_device = cJSON_GetObjectItemCaseSensitive(bundle, "device_id");
  bool valid = cJSON_IsNumber(version) && isfinite(version->valuedouble) &&
      version->valuedouble > 0 && floor(version->valuedouble) == version->valuedouble &&
      cJSON_IsArray(alarms);
  if (valid && version->valuedouble != (double)active_config_version) {
    // A persisted alarm belongs to an older acknowledged configuration. Do not
    // resurrect it under new thresholds/recipients; start clean for this revision.
    cJSON_Delete(root);
    return true;
  }
  if (valid && (!cJSON_IsString(saved_site) || !cJSON_IsString(saved_device) ||
      !cJSON_IsString(current_site) || !cJSON_IsString(current_device))) {
    cJSON_Delete(root);
    return false;
  }
  if (valid && (strcmp(saved_site->valuestring, current_site->valuestring) ||
                strcmp(saved_device->valuestring, current_device->valuestring))) {
    cJSON_Delete(root);
    return true;
  }
  bool seen[ALARM_CHANNELS + 1] = {0};
  if (valid) {
    const cJSON *item = NULL;
    cJSON_ArrayForEach(item, alarms) {
      const cJSON *channel_item = cJSON_GetObjectItemCaseSensitive(item, "channel");
      const cJSON *condition = cJSON_GetObjectItemCaseSensitive(item, "condition");
      const cJSON *sensor_uuid = cJSON_GetObjectItemCaseSensitive(item, "sensor_uuid");
      const cJSON *event_id = cJSON_GetObjectItemCaseSensitive(item, "event_id");
      const cJSON *activated_at = cJSON_GetObjectItemCaseSensitive(item, "activated_at_epoch");
      const cJSON *last_value = cJSON_GetObjectItemCaseSensitive(item, "last_value");
      bool valid_condition = cJSON_IsString(condition) &&
          (!strcmp(condition->valuestring, "CRITICAL_LOW") ||
           !strcmp(condition->valuestring, "CRITICAL_HIGH") ||
           !strcmp(condition->valuestring, "WARNING_LOW") ||
           !strcmp(condition->valuestring, "WARNING_HIGH"));
      bool valid_event_id = cJSON_IsString(event_id) && strlen(event_id->valuestring) == 32;
      if (valid_event_id) {
        for (size_t i = 0; i < 32; i++)
          if (!((event_id->valuestring[i] >= '0' && event_id->valuestring[i] <= '9') ||
                (event_id->valuestring[i] >= 'a' && event_id->valuestring[i] <= 'f')))
            valid_event_id = false;
      }
      if (!cJSON_IsNumber(channel_item) || channel_item->valueint < 1 ||
          channel_item->valueint > ALARM_CHANNELS || !valid_condition ||
          !cJSON_IsString(sensor_uuid) || strlen(sensor_uuid->valuestring) != 36 ||
          !valid_event_id || !cJSON_IsNumber(activated_at) || activated_at->valuedouble < 0 ||
          !cJSON_IsNumber(last_value) || !isfinite(last_value->valuedouble) ||
          seen[channel_item->valueint]) {
        valid = false;
        break;
      }
      const cJSON *configured = NULL, *configured_sensors =
          cJSON_GetObjectItemCaseSensitive(bioems_alarm_config_bundle(), "sensors");
      bool still_configured = false;
      cJSON_ArrayForEach(configured, configured_sensors) {
        const cJSON *configured_channel = cJSON_GetObjectItemCaseSensitive(configured, "channel");
        const cJSON *configured_uuid = cJSON_GetObjectItemCaseSensitive(configured, "sensor_uuid");
        if (cJSON_IsNumber(configured_channel) && configured_channel->valueint == channel_item->valueint &&
            cJSON_IsString(configured_uuid) && !strcmp(configured_uuid->valuestring, sensor_uuid->valuestring))
          still_configured = true;
      }
      if (!still_configured) continue;
      alarm_state_t *state = &states[channel_item->valueint];
      state->active = true;
      strlcpy(state->condition, condition->valuestring, sizeof(state->condition));
      strlcpy(state->sensor_uuid, sensor_uuid->valuestring, sizeof(state->sensor_uuid));
      strlcpy(state->event_id, event_id->valuestring, sizeof(state->event_id));
      state->activated_at_epoch = (int64_t)activated_at->valuedouble;
      state->last_value = last_value->valuedouble;
      state->active_since_us = esp_timer_get_time();
      seen[channel_item->valueint] = true;
    }
  }
  cJSON_Delete(root);
  return valid;
}

bool bioems_alarm_engine_init(const cJSON *bundle) {
  struct stat directory_info;
  if (mkdir(BIOEMS_ALARM_STATE_DIR, 0700) != 0 &&
      (stat(BIOEMS_ALARM_STATE_DIR, &directory_info) != 0 || !S_ISDIR(directory_info.st_mode)))
    return false;
  const cJSON *version = bundle ? cJSON_GetObjectItemCaseSensitive(bundle, "config_version") : NULL;
  const cJSON *sensors = bundle ? cJSON_GetObjectItemCaseSensitive(bundle, "sensors") : NULL;
  if (!cJSON_IsNumber(version) || version->valueint <= 0 || !cJSON_IsArray(sensors)) return false;
  if (initialized && active_config_version == (unsigned)version->valueint) return true;
  memset(states, 0, sizeof(states));
  active_config_version = (unsigned)version->valueint;
  initialized = false;
  state_storage_ready = false;
  if (!restore_states() || !save_states()) return false;
  initialized = true;
  return true;
}
static void fill_event(const alarm_state_t *state, const cJSON *sensor, unsigned channel,
                       double value, int64_t now, int64_t utc_epoch, bool recovered,
                       bioems_alarm_event_t *event) {
  memset(event, 0, sizeof(*event));
  event->active = !recovered;
  event->recovered = recovered;
  strlcpy(event->condition, state->condition, sizeof(event->condition));
  strlcpy(event->sensor_uuid, state->sensor_uuid, sizeof(event->sensor_uuid));
  strlcpy(event->event_id, state->event_id, sizeof(event->event_id));
  const cJSON *device = cJSON_GetObjectItemCaseSensitive(sensor, "device_id");
  if (cJSON_IsString(device)) strlcpy(event->device_id, device->valuestring, sizeof(event->device_id));
  event->channel = channel;
  event->value_celsius = value;
  event->activated_at_epoch = state->activated_at_epoch;
  event->active_seconds = state->active && now >= state->active_since_us
      ? (unsigned)((now - state->active_since_us) / 1000000) : 0;
  if (state->active && state->activated_at_epoch > 0 && utc_epoch >= state->activated_at_epoch)
    event->active_seconds = (unsigned)(utc_epoch - state->activated_at_epoch);
  strlcpy(event->severity, !strncmp(state->condition, "CRITICAL", 8) ? "CRITICAL" : "WARNING",
          sizeof(event->severity));
}
bool bioems_alarm_engine_evaluate(unsigned channel, double value, int64_t now, int64_t utc_epoch,
                                  bioems_alarm_event_t *event) {
  if (!initialized || !event || channel < 1 || channel > ALARM_CHANNELS) return false;
  if (!state_storage_ready && !save_states()) return false;
  const cJSON *bundle = bioems_alarm_config_bundle();
  const cJSON *sensors = bundle ? cJSON_GetObjectItemCaseSensitive(bundle, "sensors") : NULL;
  const cJSON *sensor = NULL, *selected = NULL;
  cJSON_ArrayForEach(sensor, sensors) {
    const cJSON *configured_channel = cJSON_GetObjectItemCaseSensitive(sensor, "channel");
    if (cJSON_IsNumber(configured_channel) && configured_channel->valueint == (int)channel) {
      selected = sensor;
      break;
    }
  }
  if (!selected) return false;
  double alarm_low = 0, alarm_high = 0, warning_low = 0, warning_high = 0;
  bool has_alarm_low = number_or_null(selected, "alarm_low", &alarm_low);
  bool has_alarm_high = number_or_null(selected, "alarm_high", &alarm_high);
  bool has_warning_low = number_or_null(selected, "warning_low", &warning_low);
  bool has_warning_high = number_or_null(selected, "warning_high", &warning_high);
  char desired[32] = "NORMAL";
  bool critical = false;
  if (has_alarm_low && value <= alarm_low) { strcpy(desired, "CRITICAL_LOW"); critical = true; }
  else if (has_warning_low && value <= warning_low) strcpy(desired, "WARNING_LOW");
  else if (has_alarm_high && value >= alarm_high) { strcpy(desired, "CRITICAL_HIGH"); critical = true; }
  else if (has_warning_high && value >= warning_high) strcpy(desired, "WARNING_HIGH");

  alarm_state_t *state = &states[channel];
  if (!strcmp(desired, "NORMAL")) {
    if (!state->active && !state->pending) return false;
    bool recovered = state->active;
    alarm_state_t previous = *state;
    if (recovered) fill_event(&previous, selected, channel, value, now, utc_epoch, true, event);
    memset(state, 0, sizeof(*state));
    if (!save_states()) {
      *state = previous;
      return false;
    }
    return recovered;
  }

  if (state->active && strcmp(state->condition, desired) != 0) {
    alarm_state_t previous = *state;
    fill_event(&previous, selected, channel, value, now, utc_epoch, true, event);
    memset(state, 0, sizeof(*state));
    if (!save_states()) {
      *state = previous;
      return false;
    }
    return true;
  }

  if (strcmp(state->condition, desired) != 0) {
    memset(state, 0, sizeof(*state));
    state->pending = true;
    strlcpy(state->condition, desired, sizeof(state->condition));
    const cJSON *sensor_uuid = cJSON_GetObjectItemCaseSensitive(selected, "sensor_uuid");
    if (!cJSON_IsString(sensor_uuid)) return false;
    strlcpy(state->sensor_uuid, sensor_uuid->valuestring, sizeof(state->sensor_uuid));
    state->pending_since_us = now;
    unsigned delay = delay_for(selected, critical);
    if (delay == 0) {
      state->pending = false;
      state->active = true;
      state->active_since_us = now;
      state->activated_at_epoch = utc_epoch;
      state->last_value = value;
      make_event_id(state->event_id);
      if (!save_states()) {
        memset(state, 0, sizeof(*state));
        return false;
      }
      fill_event(state, selected, channel, value, now, utc_epoch, false, event);
      return true;
    }
    save_states();
    return false;
  }
  if (state->pending) {
    unsigned delay = delay_for(selected, critical);
    if (now < state->pending_since_us ||
        (uint64_t)(now - state->pending_since_us) < (uint64_t)delay * 1000000) return false;
    state->pending = false;
    state->active = true;
    state->active_since_us = now;
    state->activated_at_epoch = utc_epoch;
    state->last_value = value;
    make_event_id(state->event_id);
    if (!save_states()) {
      state->active = false;
      state->pending = true;
      state->pending_since_us = now;
      state->event_id[0] = 0;
      return false;
    }
  }
  if (state->active) {
    state->last_value = value;
    fill_event(state, selected, channel, value, now, utc_epoch, false, event);
    return true;
  }
  return false;
}

void bioems_alarm_engine_clear(void) {
  memset(states, 0, sizeof(states));
  active_config_version = 0;
  initialized = false;
  state_storage_ready = false;
  unlink(ALARM_STATE_PATH);
  unlink(ALARM_STATE_TEMP);
}

bool bioems_alarm_engine_ready(void) { return initialized && state_storage_ready; }

unsigned bioems_alarm_engine_collect_active(int64_t now, int64_t utc_epoch, bioems_alarm_event_t *events,
                                            unsigned capacity) {
  if (!initialized || !events || !capacity) return 0;
  if (!state_storage_ready && !save_states()) return 0;
  const cJSON *bundle = bioems_alarm_config_bundle();
  const cJSON *sensors = bundle ? cJSON_GetObjectItemCaseSensitive(bundle, "sensors") : NULL;
  unsigned count = 0;
  for (unsigned channel = 1; channel <= ALARM_CHANNELS && count < capacity; channel++) {
    const alarm_state_t *state = &states[channel];
    if (!state->active) continue;
    const cJSON *sensor = NULL, *selected = NULL;
    cJSON_ArrayForEach(sensor, sensors) {
      const cJSON *configured_channel = cJSON_GetObjectItemCaseSensitive(sensor, "channel");
      if (cJSON_IsNumber(configured_channel) && configured_channel->valueint == (int)channel) {
        selected = sensor;
        break;
      }
    }
    if (!selected) continue;
    fill_event(state, selected, channel, state->last_value, now, utc_epoch, false, &events[count++]);
  }
  return count;
}
