#pragma once
#include <stdbool.h>
#include "gsm_protocol.h"

typedef enum {
  BIOEMS_GSM_NOT_SUBMITTED = 0,
  BIOEMS_GSM_MODEM_ACCEPTED = 1,
  BIOEMS_GSM_SUBMISSION_UNKNOWN = 2
} bioems_gsm_sms_result_t;

bool bioems_gsm_init(void);
bool bioems_gsm_read_identity(gsm_response_t *identity);
bool bioems_gsm_diagnostics(void);
bioems_gsm_sms_result_t bioems_gsm_sms_result(const char *phone, const char *message);
// Compatibility wrapper for explicit bench command; true means modem/network acceptance only.
bool bioems_gsm_sms(const char *phone, const char *message);
