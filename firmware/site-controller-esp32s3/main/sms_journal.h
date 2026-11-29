#pragma once
#include <stdbool.h>

typedef enum {
  BIOEMS_SMS_JOURNAL_QUEUED = 0,
  BIOEMS_SMS_JOURNAL_SUBMITTING = 1,
  BIOEMS_SMS_JOURNAL_NOT_SUBMITTED = 2,
  BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN = 3,
  BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED = 4
} bioems_sms_journal_status_t;

bool bioems_sms_journal_open(void);
bool bioems_sms_journal_queue(const char *idempotency_key, const char *recipient_uuid,
                             const char *phone, const char *message);
bool bioems_sms_journal_start(const char *idempotency_key);
bool bioems_sms_journal_finish(const char *idempotency_key, bioems_sms_journal_status_t status);
bool bioems_sms_journal_ready(void);
unsigned bioems_sms_journal_count(void);
unsigned bioems_sms_journal_capacity(void);
bool bioems_sms_journal_get_status(const char *idempotency_key, bioems_sms_journal_status_t *status);
