#pragma once
#include <stdbool.h>

bool bioems_sms_worker_init(void);
bool bioems_sms_worker_ready(void);
void bioems_sms_worker_set_primary_available(bool available);
bool bioems_sms_worker_enqueue(const char *idempotency_key, const char *recipient_uuid,
                               const char *phone, const char *message);
bool bioems_sms_worker_enqueue_recovery(const char *idempotency_key, const char *parent_alert_key,
                                        const char *recipient_uuid, const char *phone,
                                        const char *message);
