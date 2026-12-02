#include "sms_worker.h"
#include "gsm.h"
#include "sms_journal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <string.h>
#include <stdatomic.h>

#define TAG "bioems_sms"
#define SMS_QUEUE_DEPTH 20
#define SMS_RECOVERY_BATCH 4
#define SMS_PHONE_SIZE 20
#define SMS_MESSAGE_SIZE 161

typedef struct {
  char key[65];
  char parent_alert_key[65];
  char recipient_uuid[37];
  char phone[SMS_PHONE_SIZE];
  char message[SMS_MESSAGE_SIZE];
} sms_job_t;

static QueueHandle_t queue;
static bool ready;
static atomic_bool primary_available;
static atomic_bool replay_pending_requested;
static atomic_bool cancel_pending_requested;
static atomic_int last_primary_state = -1;
static atomic_int_fast64_t recovery_retry_not_before_us;
static atomic_int_fast64_t recovery_scan_not_before_us;
static atomic_uint_fast32_t recovery_retry_delay_ms = 5000;

static void enqueue_pending_recoveries(void);
static void schedule_recovery_retry(void) {
  int64_t now = esp_timer_get_time();
  uint_fast32_t delay_ms = atomic_load(&recovery_retry_delay_ms);
  atomic_store(&recovery_retry_not_before_us, now + (int64_t)delay_ms * 1000);
  atomic_store(&recovery_retry_delay_ms, delay_ms >= 30000 ? 60000 : delay_ms * 2);
}
static void reset_recovery_retry(void) {
  atomic_store(&recovery_retry_not_before_us, 0);
  atomic_store(&recovery_scan_not_before_us, 0);
  atomic_store(&recovery_retry_delay_ms, 5000);
}

static void enqueue_pending_recoveries(void) {
  if (!ready || !queue || atomic_load(&primary_available)) return;
  int64_t now = esp_timer_get_time();
  atomic_store(&recovery_scan_not_before_us, now + 5000000);
  if (now < atomic_load(&recovery_retry_not_before_us)) return;
  bioems_sms_journal_recovery_job_t pending[SMS_RECOVERY_BATCH];
  size_t count = 0;
  if (!bioems_sms_journal_load_pending_recoveries(pending, SMS_RECOVERY_BATCH, &count)) {
    ESP_LOGE(TAG, "Unable to scan pending recovery SMS journal records");
    return;
  }
  for (size_t i = 0; i < count; i++) {
    if (!bioems_sms_journal_requeue(pending[i].idempotency_key)) continue;
    sms_job_t job = {0};
    strlcpy(job.key, pending[i].idempotency_key, sizeof(job.key));
    strlcpy(job.parent_alert_key, pending[i].parent_alert_key, sizeof(job.parent_alert_key));
    strlcpy(job.recipient_uuid, pending[i].recipient_uuid, sizeof(job.recipient_uuid));
    strlcpy(job.phone, pending[i].phone, sizeof(job.phone));
    strlcpy(job.message, pending[i].message, sizeof(job.message));
    if (xQueueSend(queue, &job, 0) != pdTRUE) {
      bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
      schedule_recovery_retry();
      break;
    }
  }
}

static void process_pending_journal_actions(void) {
  bool cancel = atomic_exchange(&cancel_pending_requested, false);
  bool replay = atomic_exchange(&replay_pending_requested, false);
  if (cancel && !bioems_sms_journal_cancel_pending_recoveries())
    ESP_LOGE(TAG, "Unable to cancel pending recovery SMS after Platform recovery");
  if (replay && !atomic_load(&primary_available))
    enqueue_pending_recoveries();
}

static void sms_task(void *argument) {
  (void)argument;
  sms_job_t job;
  while (true) {
    process_pending_journal_actions();
    int64_t now = esp_timer_get_time();
    if (!atomic_load(&primary_available) && now >= atomic_load(&recovery_scan_not_before_us))
      enqueue_pending_recoveries();
    if (xQueueReceive(queue, &job, pdMS_TO_TICKS(500)) != pdTRUE) continue;
    if (job.parent_alert_key[0]) {
      bioems_sms_journal_status_t parent_status;
      if (!bioems_sms_journal_get_status(job.parent_alert_key, &parent_status)) {
        bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_CANCELLED);
        ESP_LOGW(TAG, "Recovery SMS cancelled: parent alert record is unavailable");
        memset(&job, 0, sizeof(job));
        process_pending_journal_actions();
        continue;
      }
      if (parent_status == BIOEMS_SMS_JOURNAL_QUEUED ||
          parent_status == BIOEMS_SMS_JOURNAL_SUBMITTING) {
        bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
        atomic_store(&recovery_scan_not_before_us, esp_timer_get_time() + 1000000);
        memset(&job, 0, sizeof(job));
        process_pending_journal_actions();
        continue;
      }
      if (parent_status != BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED) {
        bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_CANCELLED);
        ESP_LOGW(TAG, "Recovery SMS cancelled: parent alert ended without modem acceptance");
        memset(&job, 0, sizeof(job));
        process_pending_journal_actions();
        continue;
      }
    }
    if (atomic_load(&primary_available)) {
      bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
      memset(&job, 0, sizeof(job));
      process_pending_journal_actions();
      continue;
    }
    if (!bioems_sms_journal_start(job.key)) {
      memset(&job, 0, sizeof(job));
      process_pending_journal_actions();
      continue;
    }
    if (atomic_load(&primary_available)) {
      bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
      memset(&job, 0, sizeof(job));
      process_pending_journal_actions();
      continue;
    }
    bioems_gsm_sms_result_t result = bioems_gsm_sms_result(job.phone, job.message);
    bioems_sms_journal_status_t status =
      result == BIOEMS_GSM_MODEM_ACCEPTED ? BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED :
      result == BIOEMS_GSM_SUBMISSION_UNKNOWN ? BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN :
      BIOEMS_SMS_JOURNAL_NOT_SUBMITTED;
    bioems_sms_journal_finish(job.key, status);
    if (status == BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED) {
      reset_recovery_retry();
      ESP_LOGI(TAG, "MODEM_ACCEPTED key=%.16s recipient=%.8s", job.key, job.recipient_uuid);
    } else if (status == BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN) {
      ESP_LOGW(TAG, "SUBMISSION_UNKNOWN key=%.16s; automatic retry suppressed", job.key);
    } else {
      if (job.parent_alert_key[0]) schedule_recovery_retry();
      ESP_LOGW(TAG, "NOT_SUBMITTED key=%.16s; bounded retry uses exponential backoff", job.key);
    }
    memset(&job, 0, sizeof(job));
    process_pending_journal_actions();
    if (!atomic_load(&primary_available)) enqueue_pending_recoveries();
  }
}

bool bioems_sms_worker_init(void) {
  ready = false;
  if (!bioems_gsm_init() || !bioems_sms_journal_open()) return false;
  queue = xQueueCreate(SMS_QUEUE_DEPTH, sizeof(sms_job_t));
  if (!queue) return false;
  if (xTaskCreate(sms_task, "bioems_sms", 6144, NULL, 4, NULL) != pdPASS) {
    vQueueDelete(queue);
    queue = NULL;
    return false;
  }
  atomic_store(&primary_available, true);
  atomic_store(&replay_pending_requested, false);
  atomic_store(&cancel_pending_requested, false);
  atomic_store(&last_primary_state, -1);
  reset_recovery_retry();
  ready = true;
  return true;
}

bool bioems_sms_worker_ready(void) { return ready; }
void bioems_sms_worker_set_primary_available(bool available) {
  atomic_store(&primary_available, available);
  int next_state = available ? 1 : 0;
  if (atomic_exchange(&last_primary_state, next_state) == next_state) return;
  if (available) {
    reset_recovery_retry();
    atomic_store(&cancel_pending_requested, true);
  } else {
    atomic_store(&replay_pending_requested, true);
  }
}

static bool enqueue_job(const char *key, const char *parent_alert_key,
                         const char *recipient_uuid, const char *phone, const char *message) {
  if (!ready || !key || !recipient_uuid || !phone || !message ||
      (parent_alert_key && atomic_load(&primary_available)) ||
      strlen(key) != 64 || strlen(recipient_uuid) != 36 ||
      strlen(phone) >= SMS_PHONE_SIZE || strlen(message) >= SMS_MESSAGE_SIZE ||
      (parent_alert_key && strlen(parent_alert_key) != 64))
    return false;
  bool journaled = parent_alert_key
      ? bioems_sms_journal_queue_recovery(key, parent_alert_key, recipient_uuid, phone, message)
      : bioems_sms_journal_queue(key, recipient_uuid, phone, message);
  if (!journaled) return false;
  sms_job_t job = {0};
  strlcpy(job.key, key, sizeof(job.key));
  if (parent_alert_key) strlcpy(job.parent_alert_key, parent_alert_key, sizeof(job.parent_alert_key));
  strlcpy(job.recipient_uuid, recipient_uuid, sizeof(job.recipient_uuid));
  strlcpy(job.phone, phone, sizeof(job.phone));
  strlcpy(job.message, message, sizeof(job.message));
  if (xQueueSend(queue, &job, 0) != pdTRUE) {
    bioems_sms_journal_finish(key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
    return false;
  }
  return true;
}
bool bioems_sms_worker_enqueue(const char *key, const char *recipient_uuid,
                               const char *phone, const char *message) {
  return enqueue_job(key, NULL, recipient_uuid, phone, message);
}
bool bioems_sms_worker_enqueue_recovery(const char *key, const char *parent_alert_key,
                                        const char *recipient_uuid, const char *phone,
                                        const char *message) {
  return enqueue_job(key, parent_alert_key, recipient_uuid, phone, message);
}
