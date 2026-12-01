#include "gsm.h"
#include "gsm_protocol.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdio.h>
#include <string.h>

#define GSM_UART UART_NUM_2
static SemaphoreHandle_t mutex;
#if CONFIG_BIOEMS_GSM_ENABLED
static bool installed;
static bool attempted;
#endif

static bool init_locked(void) {
#if CONFIG_BIOEMS_GSM_ENABLED
  if (attempted) return installed;
  attempted = true;
  uint32_t inverse = 0;
#ifdef CONFIG_BIOEMS_GSM_RX_INVERTED
  inverse = UART_SIGNAL_RXD_INV;
#endif
  uart_config_t cfg = {.baud_rate=9600, .data_bits=UART_DATA_8_BITS,
    .parity=UART_PARITY_DISABLE, .stop_bits=UART_STOP_BITS_1,
    .flow_ctrl=UART_HW_FLOWCTRL_DISABLE, .source_clk=UART_SCLK_DEFAULT};
  if (uart_driver_install(GSM_UART, 1024, 0, 0, NULL, 0) != ESP_OK) return false;
  if (uart_param_config(GSM_UART, &cfg) != ESP_OK ||
      uart_set_pin(GSM_UART, CONFIG_BIOEMS_GSM_TX, CONFIG_BIOEMS_GSM_RX,
        UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK ||
      uart_set_line_inverse(GSM_UART, inverse) != ESP_OK) {
    uart_driver_delete(GSM_UART); return false;
  }
  installed = true;
  return true;
#else
  return false;
#endif
}
static bool lock(void) {
  return mutex && xSemaphoreTake(mutex, pdMS_TO_TICKS(1000)) == pdTRUE;
}
static bool write_all(const char *data, size_t len) {
  return uart_write_bytes(GSM_UART, data, len) == (int)len &&
    uart_wait_tx_done(GSM_UART, pdMS_TO_TICKS(1000)) == ESP_OK;
}
static bool wait_reply(gsm_response_t *r, int timeout_ms, bool prompt) {
  int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
  while (esp_timer_get_time() < deadline) {
    char byte;
    if (uart_read_bytes(GSM_UART, &byte, 1, pdMS_TO_TICKS(20)) == 1) {
      gsm_response_feed(r, byte);
      if (r->error) return false;
      if (prompt && r->prompt) return true;
      if (r->ok) return !prompt;
    }
  }
  return false;
}
static bool command(const char *cmd, gsm_response_t *response, int timeout) {
  uart_flush_input(GSM_UART);
  memset(response, 0, sizeof(*response));
  return write_all(cmd, strlen(cmd)) && wait_reply(response, timeout, false);
}
static bool prepare(void) {
  if (!init_locked()) return false;
  gsm_response_t r;
  if (!write_all("\x1b\r", 2)) return false;
  vTaskDelay(pdMS_TO_TICKS(200));
  bool awake=false;
  for (int i=0; i<3 && !awake; i++) awake = command("AT\r", &r, 1000);
  return awake && command("ATE0\r", &r, 1000) &&
    command("AT+CMGF=1\r", &r, 1000) &&
    command("AT+CSCS=\"GSM\"\r", &r, 1000) &&
    command("AT+CNMI=0,0,0,0,0\r", &r, 1000);
}
bool bioems_gsm_init(void) {
  if (!mutex) mutex = xSemaphoreCreateMutex();
  if (!mutex || xSemaphoreTake(mutex, pdMS_TO_TICKS(1500)) != pdTRUE) return false;
  bool ok = init_locked();
  xSemaphoreGive(mutex);
  return ok;
}
bool bioems_gsm_read_identity(gsm_response_t *identity) {
  if (!identity || !lock()) return false;
  memset(identity, 0, sizeof(*identity));
  gsm_response_t r;
  bool ready = prepare();
  if (ready) {
    if (command("AT+CPIN?\r", &r, 2000)) {
      identity->sim_ready = r.sim_ready;
    }
    if (command("AT+CCID\r", &r, 2000))
      strlcpy(identity->iccid, r.iccid, sizeof(identity->iccid));
    if (command("AT+CIMI\r", &r, 2000))
      strlcpy(identity->imsi, r.imsi, sizeof(identity->imsi));
    // MSISDN is optional; many SIMs do not store their own phone number.
    if (command("AT+CNUM\r", &r, 2000))
      strlcpy(identity->msisdn, r.msisdn, sizeof(identity->msisdn));
    if (command("AT+CSQ\r", &r, 2000) && r.signal_valid) {
      identity->signal_rssi = r.signal_rssi;
      identity->signal_ber = r.signal_ber;
      identity->signal_valid = true;
    }
  }
  xSemaphoreGive(mutex);
  return ready;
}
static void print_masked(const char *label, const char *value) {
  size_t len = value ? strlen(value) : 0;
  if (!len) {
    printf("  %s: NOT AVAILABLE\n", label);
    return;
  }
  printf("  %s: ", label);
  if (len <= 4) printf("****");
  else {
    for (size_t i=0; i<len-4; ++i) putchar('*');
    printf("%s", value+len-4);
  }
  putchar('\n');
}
bool bioems_gsm_diagnostics(void) {
  gsm_response_t identity = {0}, r = {0};
  bool identity_read = bioems_gsm_read_identity(&identity);
  if (!lock()) return false;
  bool registered = prepare() && command("AT+CREG?\r", &r, 2000) && r.registered;
  xSemaphoreGive(mutex);
  printf("SIM800L DIAGNOSTICS\n");
  printf("  MODEM: %s\n", identity_read ? "DETECTED" : "NOT READY");
  printf("  SIM: %s\n", identity.sim_ready ? "READY" : "NOT READY / UNKNOWN");
  print_masked("ICCID", identity.iccid);
  print_masked("IMSI", identity.imsi);
  print_masked("MSISDN", identity.msisdn);
  printf("  NETWORK: %s\n", registered ? "REGISTERED" : "NOT REGISTERED");
  if (identity.signal_valid)
    printf("  SIGNAL CSQ: %d/31 (BER %d)\n", identity.signal_rssi, identity.signal_ber);
  else
    printf("  SIGNAL CSQ: NOT AVAILABLE\n");
  printf("  SMS: %s\n", registered ? "MODEM READY (handset delivery requires HQT-5)" : "NOT READY");
  return identity_read && identity.sim_ready && registered;
}
bioems_gsm_sms_result_t bioems_gsm_sms_result(const char *phone, const char *message) {
  if (!gsm_phone_valid(phone) || !gsm_message_valid(message) || !lock())
    return BIOEMS_GSM_NOT_SUBMITTED;
  gsm_response_t r;
  bioems_gsm_sms_result_t result = BIOEMS_GSM_NOT_SUBMITTED;
  bool ready = prepare() && command("AT+CREG?\r", &r, 2000) && r.registered;
  if (ready) {
    char cmd[48];
    snprintf(cmd, sizeof(cmd), "AT+CMGS=\"%s\"\r", phone);
    uart_flush_input(GSM_UART);
    memset(&r, 0, sizeof(r));
    bool prompt = write_all(cmd, strlen(cmd)) && wait_reply(&r, 5000, true);
    if (prompt) {
      bool text_written = write_all(message, strlen(message));
      bool submit_written = text_written && write_all("\x1a", 1);
      if (!text_written) {
        write_all("\x1b\r", 2);
        result = BIOEMS_GSM_NOT_SUBMITTED;
      } else if (!submit_written) {
        result = BIOEMS_GSM_SUBMISSION_UNKNOWN;
      } else if (wait_reply(&r, 60000, false) && r.sms_reference) {
        result = BIOEMS_GSM_MODEM_ACCEPTED;
      } else {
        result = BIOEMS_GSM_SUBMISSION_UNKNOWN;
        write_all("\x1b\r", 2);
      }
    }
  }
  xSemaphoreGive(mutex);
  printf("GSM SMS: %s\n", result == BIOEMS_GSM_MODEM_ACCEPTED
    ? "MODEM_ACCEPTED (handset delivery not confirmed)"
    : result == BIOEMS_GSM_SUBMISSION_UNKNOWN
      ? "SUBMISSION_UNKNOWN (not retried)"
      : "NOT_SUBMITTED");
  return result;
}
bool bioems_gsm_sms(const char *phone, const char *message) {
  return bioems_gsm_sms_result(phone, message) == BIOEMS_GSM_MODEM_ACCEPTED;
}
