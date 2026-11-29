#include "sms_worker.h"
#include "gsm.h"
#include "sms_journal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <string.h>
#include <stdatomic.h>

#define TAG "bioems_sms"
#define SMS_QUEUE_DEPTH 20
#define SMS_PHONE_SIZE 20
#define SMS_MESSAGE_SIZE 161

typedef struct {
  char key[65];
  char recipient_uuid[37];
  char phone[SMS_PHONE_SIZE];
  char message[SMS_MESSAGE_SIZE];
} sms_job_t;

static QueueHandle_t queue;
static bool ready;
static atomic_bool primary_available;

static void sms_task(void *argument) {
  (void)argument;
  sms_job_t job;
  while (true) {
    if (xQueueReceive(queue, &job, portMAX_DELAY) != pdTRUE) continue;
    if (atomic_load(&primary_available)) {
      bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
      memset(&job, 0, sizeof(job));
      continue;
    }
    if (!bioems_sms_journal_start(job.key)) continue;
    if (atomic_load(&primary_available)) {
      bioems_sms_journal_finish(job.key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
      memset(&job, 0, sizeof(job));
      continue;
    }
    bioems_gsm_sms_result_t result = bioems_gsm_sms_result(job.phone, job.message);
    bioems_sms_journal_status_t status =
      result == BIOEMS_GSM_MODEM_ACCEPTED ? BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED :
      result == BIOEMS_GSM_SUBMISSION_UNKNOWN ? BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN :
      BIOEMS_SMS_JOURNAL_NOT_SUBMITTED;
    bioems_sms_journal_finish(job.key, status);
    if (status == BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED)
      ESP_LOGI(TAG, "MODEM_ACCEPTED key=%.16s recipient=%.8s", job.key, job.recipient_uuid);
    else if (status == BIOEMS_SMS_JOURNAL_SUBMISSION_UNKNOWN)
      ESP_LOGW(TAG, "SUBMISSION_UNKNOWN key=%.16s; automatic retry suppressed", job.key);
    else
      ESP_LOGW(TAG, "NOT_SUBMITTED key=%.16s; bounded retry may occur", job.key);
    memset(&job, 0, sizeof(job));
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
  ready = true;
  return true;
}

bool bioems_sms_worker_ready(void) { return ready; }
void bioems_sms_worker_set_primary_available(bool available) {
  atomic_store(&primary_available, available);
}

bool bioems_sms_worker_enqueue(const char *key, const char *recipient_uuid,
                               const char *phone, const char *message) {
  if (!ready || !key || !recipient_uuid || !phone || !message ||
      strlen(key) != 64 || strlen(recipient_uuid) != 36 ||
      strlen(phone) >= SMS_PHONE_SIZE || strlen(message) >= SMS_MESSAGE_SIZE)
    return false;
  if (!bioems_sms_journal_queue(key, recipient_uuid, phone, message)) return false;
  sms_job_t job = {0};
  strlcpy(job.key, key, sizeof(job.key));
  strlcpy(job.recipient_uuid, recipient_uuid, sizeof(job.recipient_uuid));
  strlcpy(job.phone, phone, sizeof(job.phone));
  strlcpy(job.message, message, sizeof(job.message));
  if (xQueueSend(queue, &job, 0) != pdTRUE) {
    bioems_sms_journal_finish(key, BIOEMS_SMS_JOURNAL_NOT_SUBMITTED);
    return false;
  }
  return true;
}
