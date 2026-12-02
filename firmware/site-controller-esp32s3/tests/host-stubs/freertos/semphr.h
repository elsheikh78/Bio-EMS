#pragma once
#include "freertos/FreeRTOS.h"
#include <stdatomic.h>
typedef atomic_flag *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) {
  static atomic_flag host_mutex = ATOMIC_FLAG_INIT;
  return &host_mutex;
}
static inline int xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t timeout) {
  (void)timeout;
  while (atomic_flag_test_and_set_explicit(mutex, memory_order_acquire)) { }
  return pdTRUE;
}
static inline int xSemaphoreGive(SemaphoreHandle_t mutex) {
  atomic_flag_clear_explicit(mutex, memory_order_release);
  return pdTRUE;
}
