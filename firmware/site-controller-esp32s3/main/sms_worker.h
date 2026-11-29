#pragma once
#include <stdbool.h>

bool bioems_sms_worker_init(void);
bool bioems_sms_worker_ready(void);
bool bioems_sms_worker_enqueue(const char *idempotency_key, const char *recipient_uuid,
                               const char *phone, const char *message);
