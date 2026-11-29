#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cJSON.h"

typedef struct {
  bool active;
  bool recovered;
  char severity[9];
  char condition[32];
  char sensor_uuid[37];
  char device_id[101];
  char event_id[33];
  unsigned channel;
  unsigned active_seconds;
  int64_t activated_at_epoch;
  double value_celsius;
} bioems_alarm_event_t;

bool bioems_alarm_engine_init(const cJSON *bundle);
bool bioems_alarm_engine_ready(void);
void bioems_alarm_engine_clear(void);
bool bioems_alarm_engine_evaluate(unsigned channel, double value_celsius,
                                  int64_t monotonic_us, int64_t utc_epoch, bioems_alarm_event_t *event);
unsigned bioems_alarm_engine_collect_active(int64_t monotonic_us, int64_t utc_epoch,
                                            bioems_alarm_event_t *events, unsigned capacity);
