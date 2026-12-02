#include "offline_alarm_engine.h"
#include "offline_alarm_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static cJSON *active_bundle;
static int64_t fake_time_us = 1000000;

const cJSON *bioems_alarm_config_bundle(void) { return active_bundle; }
int64_t esp_timer_get_time(void) { return fake_time_us; }
void esp_fill_random(void *buffer, size_t length) {
  static unsigned char value = 0x31;
  unsigned char *bytes = buffer;
  for (size_t i = 0; i < length; i++) bytes[i] = value++;
}
size_t strlcpy(char *destination, const char *source, size_t size) {
  size_t length = strlen(source);
  if (size) {
    size_t copy = length < size - 1 ? length : size - 1;
    memcpy(destination, source, copy);
    destination[copy] = 0;
  }
  return length;
}
static cJSON *make_bundle(unsigned version) {
  cJSON *bundle = cJSON_CreateObject();
  assert(bundle);
  cJSON_AddNumberToObject(bundle, "config_version", version);
  cJSON_AddStringToObject(bundle, "site_uuid", "e70cb67a-0ab0-4e57-ac61-d6142990ca37");
  cJSON_AddStringToObject(bundle, "device_id", "CTRL-TEST");
  cJSON *sensors = cJSON_AddArrayToObject(bundle, "sensors");
  cJSON *sensor = cJSON_CreateObject();
  assert(sensors && sensor);
  cJSON_AddNumberToObject(sensor, "channel", 1);
  cJSON_AddStringToObject(sensor, "sensor_uuid", "8ae946c2-1424-44e8-b98d-ae2fd2f2273e");
  cJSON_AddStringToObject(sensor, "device_id", "CTRL-TEST");
  cJSON_AddNumberToObject(sensor, "warning_high", 5);
  cJSON_AddNumberToObject(sensor, "alarm_high", 10);
  cJSON_AddNumberToObject(sensor, "warning_delay_seconds", 0);
  cJSON_AddNumberToObject(sensor, "critical_delay_seconds", 0);
  cJSON_AddItemToArray(sensors, sensor);
  return bundle;
}
int main(void) {
  const char *directory = "/tmp/bioems-alarm-engine-test";
  unlink("/tmp/bioems-alarm-engine-test/alarm_state.json");
  unlink("/tmp/bioems-alarm-engine-test/alarm_state.tmp");
  rmdir(directory);
  active_bundle = make_bundle(1);
  assert(bioems_alarm_engine_init(active_bundle));
  bioems_alarm_event_t event = {0};
  assert(bioems_alarm_engine_evaluate(1, 6.0, fake_time_us, 1760000000, &event));
  assert(event.active && !event.recovered);
  bioems_alarm_event_t active[2] = {0};
  assert(bioems_alarm_engine_collect_active(fake_time_us, 1760000000, active, 2) == 1);
  cJSON_Delete(active_bundle);
  active_bundle = make_bundle(2);
  assert(bioems_alarm_engine_init(active_bundle));
  assert(bioems_alarm_engine_collect_active(fake_time_us, 1760000000, active, 2) == 0);
  FILE *file = fopen("/tmp/bioems-alarm-engine-test/alarm_state.json", "rb");
  assert(file);
  char json[4096];
  size_t length = fread(json, 1, sizeof(json) - 1, file);
  assert(!ferror(file));
  fclose(file);
  json[length] = 0;
  cJSON *persisted = cJSON_Parse(json);
  assert(persisted);
  const cJSON *version = cJSON_GetObjectItemCaseSensitive(persisted, "config_version");
  const cJSON *alarms = cJSON_GetObjectItemCaseSensitive(persisted, "active_alarms");
  assert(cJSON_IsNumber(version) && version->valueint == 2);
  assert(cJSON_IsArray(alarms) && cJSON_GetArraySize(alarms) == 0);
  cJSON_Delete(persisted);
  bioems_alarm_engine_clear();
  cJSON_Delete(active_bundle);
  active_bundle = NULL;
  rmdir(directory);
  puts("Offline alarm persisted-config version isolation: PASS");
  return 0;
}
