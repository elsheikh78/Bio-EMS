#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "cJSON.h"

typedef enum {
  BIOEMS_CONFIG_CHUNK_REJECTED = -1,
  BIOEMS_CONFIG_CHUNK_MORE = 0,
  BIOEMS_CONFIG_CHUNK_COMPLETE = 1
} bioems_config_chunk_result_t;

bool bioems_alarm_config_init(const char *site_uuid, const char *device_id);
void bioems_alarm_config_clear(void);
void bioems_alarm_config_reset_transfer(void);
size_t bioems_alarm_config_next_offset(void);
bioems_config_chunk_result_t bioems_alarm_config_accept_chunk(const cJSON *chunk);
bool bioems_alarm_config_ready(void);
const cJSON *bioems_alarm_config_bundle(void);
unsigned bioems_alarm_config_version(void);
const char *bioems_alarm_config_checksum(void);
