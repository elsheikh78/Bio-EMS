#pragma once
#include "freertos/FreeRTOS.h"
typedef void *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) {
  static int host_mutex;
  return &host_mutex;
}
static inline int xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t timeout) {
  (void)mutex;
  (void)timeout;
  return pdTRUE;
}
static inline int xSemaphoreGive(SemaphoreHandle_t mutex) {
  (void)mutex;
  return pdTRUE;
}
