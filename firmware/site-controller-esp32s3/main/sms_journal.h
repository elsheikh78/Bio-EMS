#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef enum {
  BIOEMS_SMS_JOURNAL_QUEUED = 0,
  BIOEMS_SMS_JOURNAL_SUBMITTING = 1,
  BIOEMS_SMS_JOURNAL_NOT_SUBMITTED = 2,
  BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN = 3,
  BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED = 4,
  BIOEMS_SMS_JOURNAL_CANCELLED = 5
} bioems_sms_journal_status_t;

#define BIOEMS_SMS_JOURNAL_KEY_SIZE 65
#define BIOEMS_SMS_JOURNAL_RECIPIENT_SIZE 37
#define BIOEMS_SMS_JOURNAL_PHONE_SIZE 20
#define BIOEMS_SMS_JOURNAL_MESSAGE_SIZE 161

typedef struct {
  char idempotency_key[BIOEMS_SMS_JOURNAL_KEY_SIZE];
  char parent_alert_key[BIOEMS_SMS_JOURNAL_KEY_SIZE];
  char recipient_uuid[BIOEMS_SMS_JOURNAL_RECIPIENT_SIZE];
  char phone[BIOEMS_SMS_JOURNAL_PHONE_SIZE];
  char message[BIOEMS_SMS_JOURNAL_MESSAGE_SIZE];
} bioems_sms_journal_recovery_job_t;

bool bioems_sms_journal_open(void);
bool bioems_sms_journal_queue(const char *idempotency_key, const char *recipient_uuid,
                             const char *phone, const char *message);
bool bioems_sms_journal_queue_recovery(const char *idempotency_key, const char *parent_alert_key,
                                       const char *recipient_uuid, const char *phone,
                                       const char *message);
bool bioems_sms_journal_load_pending_recoveries(bioems_sms_journal_recovery_job_t *jobs,
                                                size_t capacity, size_t *count_out);
bool bioems_sms_journal_requeue(const char *idempotency_key);
bool bioems_sms_journal_cancel_pending_recoveries(void);
bool bioems_sms_journal_start(const char *idempotency_key);
bool bioems_sms_journal_finish(const char *idempotency_key, bioems_sms_journal_status_t status);
bool bioems_sms_journal_ready(void);
unsigned bioems_sms_journal_count(void);
unsigned bioems_sms_journal_capacity(void);
bool bioems_sms_journal_get_status(const char *idempotency_key, bioems_sms_journal_status_t *status);
