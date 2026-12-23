#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "cJSON.h"
#include "esp_event.h"
#include "esp_flash_encrypt.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_secure_boot.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "tls_policy.h"
#include "usb_update.h"

#include "bioems_version.h"
#include "console_line.h"
#include "ble_relay.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "ethernet.h"
#include "freertos/semphr.h"
#include "gsm.h"
#include "offline_queue.h"
#include "offline_alarm_config.h"
#include "offline_alarm_engine.h"
#include "sms_journal.h"
#include "sms_worker.h"
#include "mbedtls/sha256.h"
#ifdef BIOEMS_NETWORK_BENCH
#include "mbedtls/base64.h"
#include <arpa/inet.h>
#endif
#include "relay_crypto.h"
#include "rtc.h"
#include "runtime_policy.h"
#include "sd_storage.h"
#include "direct_ds18b20.h"
#include "direct_history.h"
#include <net/if.h>
#include <stdatomic.h>
#include <strings.h>

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAILED_BIT BIT1
#define MAX_URL 192
#define MAX_NVS_TEXT 192
#define MAX_CA_PEM 4096

static atomic_bool clock_trusted;
static atomic_bool server_time_synced;
static SemaphoreHandle_t clock_mutex;
static SemaphoreHandle_t acquisition_mutex;
static bool rtc_ready;
static bool storage_ready;
static atomic_uint queued_records;
static char ca_pem[MAX_CA_PEM];
static size_t ca_base64_length;

static const char *TAG = "bioems";
static EventGroupHandle_t wifi_events;
static int wifi_retry_count;
static bool wifi_running;
static esp_netif_t *wifi_netif;
static const char *active_transport = "offline";
static int64_t primary_unavailable_since_us;
static bool local_alarm_engine_ready;
static bool direct_bus_ready;
#ifdef BIOEMS_NETWORK_BENCH
/* Volatile, physical USB-authorized session. Never substitute bench data for
 * customer telemetry, binding, policy, time sync, SD queue or SMS. */
static atomic_bool bench_running;
static char bench_ssid[33], bench_password[65], bench_token[65], bench_origin[MAX_URL];
static char bench_cert[MAX_CA_PEM], bench_cert64[MAX_CA_PEM];
static int64_t bench_deadline;
static unsigned bench_sequence;
static char bench_last_ack[33];
#define BENCH_BINDING "bioems-network-bench"
#endif

typedef struct {
  char *data;
  size_t length;
  size_t capacity;
} http_buffer_t;

static esp_err_t nvs_set_text(const char *key, const char *value) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open("bioems", NVS_READWRITE, &handle);
  if (err != ESP_OK)
    return err;
  err = nvs_set_str(handle, key, value);
  if (err == ESP_OK)
    err = nvs_commit(handle);
  nvs_close(handle);
  return err;
}

static bool nvs_get_text(const char *key, char *buffer, size_t size) {
  nvs_handle_t handle;
  if (nvs_open("bioems", NVS_READONLY, &handle) != ESP_OK)
    return false;
  size_t required = size;
  esp_err_t err = nvs_get_str(handle, key, buffer, &required);
  nvs_close(handle);
  return err == ESP_OK;
}

static bool read_direct_map(bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS]) {
  char map[BIOEMS_DIRECT_MAP_LEN + 1];
  return nvs_get_text("direct_map", map, sizeof(map)) && bioems_direct_map_parse(map, probes);
}

typedef enum { DIRECT_UNBOUND, DIRECT_BOUND, DIRECT_BINDING_INVALID } direct_binding_state_t;

static direct_binding_state_t direct_binding_state(void) {
  nvs_handle_t handle;
  esp_err_t result = nvs_open("bioems", NVS_READONLY, &handle);
  if (result == ESP_ERR_NVS_NOT_FOUND)
    return DIRECT_UNBOUND;
  if (result != ESP_OK)
    return DIRECT_BINDING_INVALID;
  char binding[40];
  size_t size = sizeof(binding);
  result = nvs_get_str(handle, "binding_id", binding, &size);
  nvs_close(handle);
  if (result == ESP_ERR_NVS_NOT_FOUND || (result == ESP_OK && !binding[0]))
    return DIRECT_UNBOUND;
  if (result != ESP_OK)
    return DIRECT_BINDING_INVALID;
  bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS];
  return read_direct_map(probes) ? DIRECT_BOUND : DIRECT_BINDING_INVALID;
}

#define HEALTH_JOURNAL_LIMIT 12288
#define HEALTH_JOURNAL_KEY "health_journal"
#define HEALTH_ARCHIVE_KEY "health_archive"

/* Return 0 only for a known empty journal, 1 for pending history, -1 for
 * uncertain/unreadable contents. Never let uncertainty authorize a cutover. */
static int read_pending_health(nvs_handle_t handle, char **raw, size_t *size) {
  *raw = NULL;
  *size = 0;
  esp_err_t result = nvs_get_str(handle, HEALTH_JOURNAL_KEY, NULL, size);
  if (result == ESP_ERR_NVS_NOT_FOUND) return 0;
  if (result != ESP_OK || *size < 3 || *size > HEALTH_JOURNAL_LIMIT) return -1;
  char *text = malloc(*size);
  if (!text) return -1;
  if (nvs_get_str(handle, HEALTH_JOURNAL_KEY, text, size) != ESP_OK) {
    free(text);
    return -1;
  }
  cJSON *journal = cJSON_ParseWithOpts(text, NULL, true);
  if (!cJSON_IsArray(journal)) {
    cJSON_Delete(journal);
    free(text);
    return -1;
  }
  int count = cJSON_GetArraySize(journal);
  cJSON_Delete(journal);
  if (!count) {
    free(text);
    return 0;
  }
  *raw = text;
  return 1;
}

static bool pending_health_clear_for_pairing(void) {
  nvs_handle_t handle;
  esp_err_t result = nvs_open("bioems", NVS_READONLY, &handle);
  if (result == ESP_ERR_NVS_NOT_FOUND) return true;
  if (result != ESP_OK) return false;
  char *raw;
  size_t size;
  int state = read_pending_health(handle, &raw, &size);
  free(raw);
  nvs_close(handle);
  return state == 0;
}

static bool archive_pending_health(nvs_handle_t handle) {
  char *raw;
  size_t size;
  int state = read_pending_health(handle, &raw, &size);
  if (state <= 0) return state == 0;

  size_t archive_size = 0;
  esp_err_t query = nvs_get_str(handle, HEALTH_ARCHIVE_KEY, NULL, &archive_size);
  bool ok = false;
  if (query == ESP_ERR_NVS_NOT_FOUND) {
    if (direct_archive_action(raw, size, NULL, 0) != DIRECT_ARCHIVE_WRITE ||
        nvs_set_str(handle, HEALTH_ARCHIVE_KEY, raw) != ESP_OK ||
        nvs_commit(handle) != ESP_OK)
      goto done;
    archive_size = size;
  } else if (query != ESP_OK) {
    goto done;
  }

  // Look back after commit, or verify a byte-identical prior archive on retry.
  if (archive_size != size) goto done;
  char *archive = malloc(archive_size);
  if (archive) {
    ok = nvs_get_str(handle, HEALTH_ARCHIVE_KEY, archive, &archive_size) == ESP_OK &&
         direct_archive_action(raw, size, archive, archive_size) == DIRECT_ARCHIVE_ALREADY_VERIFIED;
    free(archive);
  }
done:
  free(raw);
  return ok;
}

static bool sd_queue_allows_binding(const char *binding) {
  if (!storage_ready) return false;
  char record[OFFLINE_RECORD_MAX];
  int result = offline_queue_peek(record, sizeof(record));
  if (result <= 0) return result == 0;
  cJSON *root = cJSON_ParseWithOpts(record, NULL, true);
  const cJSON *owner = cJSON_GetObjectItemCaseSensitive(root, "binding");
  bool matches = cJSON_IsString(owner) &&
                 direct_queue_accepts_owner(owner->valuestring, binding);
  cJSON_Delete(root);
  return matches;
}

static bool direct_pins_available(void) {
  const int reserved[] = {
      CONFIG_BIOEMS_ETH_MOSI, CONFIG_BIOEMS_ETH_MISO, CONFIG_BIOEMS_ETH_SCLK, CONFIG_BIOEMS_ETH_CS,
#if CONFIG_BIOEMS_SD_ENABLED
      CONFIG_BIOEMS_SD_MOSI, CONFIG_BIOEMS_SD_MISO, CONFIG_BIOEMS_SD_SCLK, CONFIG_BIOEMS_SD_CS,
#endif
#if CONFIG_BIOEMS_RTC_ENABLED
      CONFIG_BIOEMS_RTC_SDA, CONFIG_BIOEMS_RTC_SCL,
#endif
#if CONFIG_BIOEMS_GSM_ENABLED
      CONFIG_BIOEMS_GSM_TX, CONFIG_BIOEMS_GSM_RX,
#endif
      CONFIG_BIOEMS_MAINS_GOOD_GPIO, CONFIG_BIOEMS_BATTERY_LOW_GPIO,
  };
  for (size_t i = 0; i < BIOEMS_DIRECT_BUS_COUNT; ++i)
    for (size_t j = 0; j < sizeof(reserved) / sizeof(reserved[0]); ++j)
      if (bioems_direct_bus_pins[i] == reserved[j])
        return false;
  return true;
}

// Only USB provisioning or an authenticated HTTPS response may initialise RTC trust.
// Persist invalidation BEFORE a date write so power loss cannot trust partial registers.
static bool sync_clock(time_t epoch) {
  if (!clock_mutex || xSemaphoreTake(clock_mutex, pdMS_TO_TICKS(1500)) != pdTRUE)
    return false;
  struct timeval utc = {.tv_sec = epoch, .tv_usec = 0};
  bool ok = settimeofday(&utc, NULL) == 0;
  if (ok) {
    atomic_store(&clock_trusted, true);
    if (rtc_ready) {
      bool saved = nvs_set_text("rtc_valid", "0") == ESP_OK && bioems_rtc_set(epoch) &&
                   nvs_set_text("rtc_valid", "1") == ESP_OK;
      if (!saved)
        ESP_LOGW(TAG, "RTC_WRITE_FAILED: current boot time valid, battery restore not trusted");
    }
  }
  xSemaphoreGive(clock_mutex);
  return ok;
}

static void hardware_uid(char out[33]) {
  uint8_t mac[6];
  ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
  snprintf(out, 33, "%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id,
                               void *event_data) {
  (void)arg;
  (void)event_data;
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
    return;
  }
  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
    xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
    if (!runtime_policy_wifi_enabled())
      return;
    if (wifi_retry_count < 5) {
      wifi_retry_count++;
      esp_wifi_connect();
    } else {
      xEventGroupSetBits(wifi_events, WIFI_FAILED_BIT);
    }
    return;
  }
  if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    wifi_retry_count = 0;
    xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
  }
}

static bool network_started;
static bool connect_wifi(void) {
  char ssid[33] = {0};
  char password[65] = {0};
  bool configured = false;
#ifdef BIOEMS_NETWORK_BENCH
  if (atomic_load(&bench_running)) {
    strlcpy(ssid, bench_ssid, sizeof(ssid));
    strlcpy(password, bench_password, sizeof(password));
    configured = true;
  }
#endif
  if (!configured) configured = runtime_policy_wifi_credentials(ssid, sizeof(ssid), password, sizeof(password));
  if (!configured && !nvs_get_text("wifi_ssid", ssid, sizeof(ssid))) {
    if (wifi_running) {
      esp_wifi_stop();
      wifi_running = false;
      xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT);
    }
    printf("wifi not configured; use: setwifi <ssid> <password>\n");
    return false;
  }
  if (!configured) nvs_get_text("wifi_pass", password, sizeof(password));

  if (wifi_events) {
    wifi_config_t current = {0};
    if (esp_wifi_get_config(WIFI_IF_STA, &current) != ESP_OK) return false;
    if (!wifi_running ||
        (strncmp((char *)current.sta.ssid, ssid, sizeof(current.sta.ssid)) ||
         strncmp((char *)current.sta.password, password, sizeof(current.sta.password)))) {
      esp_wifi_stop();
      wifi_running = false;
      xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT);
      wifi_retry_count = 0;
      memset(&current, 0, sizeof(current));
      memcpy(current.sta.ssid, ssid, strlen(ssid));
      strlcpy((char *)current.sta.password, password, sizeof(current.sta.password));
      current.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
      if (esp_wifi_set_config(WIFI_IF_STA, &current) != ESP_OK || esp_wifi_start() != ESP_OK) return false;
      wifi_running = true;
    }
    if (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT)
      return true;
    esp_wifi_connect();
    return (xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE,
                                pdMS_TO_TICKS(100)) &
            WIFI_CONNECTED_BIT) != 0;
  }
  wifi_events = xEventGroupCreate();
  /* shared network stack initialized at boot */
  esp_err_t loop_result = esp_event_loop_create_default();
  if (loop_result != ESP_OK && loop_result != ESP_ERR_INVALID_STATE) {
    ESP_ERROR_CHECK(loop_result);
  }
  wifi_netif = esp_netif_create_default_wifi_sta();

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(
      esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
  ESP_ERROR_CHECK(
      esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

  wifi_config_t wifi_config = {0};
  memcpy(wifi_config.sta.ssid, ssid, strlen(ssid));
  strlcpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password));
  wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
  ESP_ERROR_CHECK(esp_wifi_start());
  wifi_running = true;

  EventBits_t bits = xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT, pdFALSE,
                                         pdFALSE, pdMS_TO_TICKS(100));
  return (bits & WIFI_CONNECTED_BIT) != 0;
}

static bool connect_network(void) {
  network_started = true;
  if (!runtime_policy.wifi && wifi_events && (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT))
    esp_wifi_disconnect();
  bool eth = runtime_policy.ethernet && bioems_ethernet_connect();
  bool wifi = runtime_policy.wifi && connect_wifi();
  return eth || wifi || (runtime_policy.bluetooth && bioems_ble_ready());
}
static bool network_ready(void) {
  return (runtime_policy.ethernet && bioems_ethernet_ready()) ||
         (runtime_policy.wifi && wifi_events &&
          (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT)) ||
         (runtime_policy.bluetooth && bioems_ble_ready());
}
static esp_err_t http_event(esp_http_client_event_t *event) {
  http_buffer_t *buffer = (http_buffer_t *)event->user_data;
  if (event->event_id != HTTP_EVENT_ON_DATA || !buffer || event->data_len <= 0) {
    return ESP_OK;
  }

  size_t required = buffer->length + (size_t)event->data_len + 1;
  if (required > 8192)
    return ESP_ERR_NO_MEM;
  if (required > buffer->capacity) {
    size_t next = required + 512;
    char *resized = realloc(buffer->data, next);
    if (!resized)
      return ESP_ERR_NO_MEM;
    buffer->data = resized;
    buffer->capacity = next;
  }

  memcpy(buffer->data + buffer->length, event->data, event->data_len);
  buffer->length += event->data_len;
  buffer->data[buffer->length] = '\0';
  return ESP_OK;
}

static bool valid_pairing_code(const char *code) {
  if (!code || strlen(code) != 12)
    return false;
  for (size_t i = 0; i < 12; i++) {
    if (!isdigit((unsigned char)code[i]))
      return false;
  }
  return true;
}

static bool persist_pairing_response(const char *body) {
  cJSON *root = cJSON_Parse(body);
  if (!root)
    return false;

  const cJSON *binding = cJSON_GetObjectItemCaseSensitive(root, "platform_binding_id");
  const cJSON *telemetry_token = cJSON_GetObjectItemCaseSensitive(root, "telemetry_token");
  const cJSON *installation = cJSON_GetObjectItemCaseSensitive(root, "installation_id");
  const cJSON *device = cJSON_GetObjectItemCaseSensitive(root, "device_id");
  const cJSON *site = cJSON_GetObjectItemCaseSensitive(root, "site_code");
  const cJSON *site_uuid = cJSON_GetObjectItemCaseSensitive(root, "site_uuid");
  const cJSON *mqtt = cJSON_GetObjectItemCaseSensitive(root, "mqtt");
  const cJSON *telemetry = mqtt ? cJSON_GetObjectItemCaseSensitive(mqtt, "telemetry_topic") : NULL;
  const cJSON *heartbeat = mqtt ? cJSON_GetObjectItemCaseSensitive(mqtt, "heartbeat_topic") : NULL;
  const cJSON *configuration = cJSON_GetObjectItemCaseSensitive(root, "configuration");
  const cJSON *revision =
      configuration ? cJSON_GetObjectItemCaseSensitive(configuration, "revision") : NULL;
  const cJSON *checksum =
      configuration ? cJSON_GetObjectItemCaseSensitive(configuration, "checksum") : NULL;
  const cJSON *configured_device =
      configuration ? cJSON_GetObjectItemCaseSensitive(configuration, "device") : NULL;
  const cJSON *acquisition =
      configured_device ? cJSON_GetObjectItemCaseSensitive(configured_device, "sensorAcquisition") : NULL;
  bool direct = cJSON_IsString(acquisition) && strcmp(acquisition->valuestring, BIOEMS_DIRECT_PROFILE) == 0;
  // A registration with retired module metadata is not a Direct binding.
  if (!direct || cJSON_HasObjectItem(configured_device, "simModules")) {
    cJSON_Delete(root);
    return false;
  }
  const cJSON *mappings =
      configured_device ? cJSON_GetObjectItemCaseSensitive(configured_device, "mappings") : NULL;

  bool valid = cJSON_IsString(binding) && binding->valuestring[0] &&
               strlen(binding->valuestring) < 40 && cJSON_IsString(installation) && cJSON_IsString(device) &&
               cJSON_IsString(site) && cJSON_IsString(site_uuid) && strlen(site_uuid->valuestring) == 36 &&
               cJSON_IsString(telemetry) && cJSON_IsString(heartbeat) &&
               cJSON_IsNumber(revision) && cJSON_IsString(checksum);
  valid = valid && cJSON_IsString(telemetry_token) && strlen(telemetry_token->valuestring) == 64;
  char direct_map[BIOEMS_DIRECT_MAP_LEN + 1] = {0};
  {
    memset(direct_map, '-', BIOEMS_DIRECT_MAP_LEN);
    if (!direct_bus_ready || !cJSON_IsArray(mappings) || cJSON_GetArraySize(mappings) < 1 ||
        cJSON_GetArraySize(mappings) > BIOEMS_DIRECT_CHANNELS)
      valid = false;
    const cJSON *mapping = NULL;
    cJSON_ArrayForEach(mapping, mappings) {
      const cJSON *channel = cJSON_GetObjectItemCaseSensitive(mapping, "channel");
      const cJSON *bus = cJSON_GetObjectItemCaseSensitive(mapping, "sensorBus");
      const cJSON *rom = cJSON_GetObjectItemCaseSensitive(mapping, "sensorRom");
      uint8_t decoded[8];
      if (!cJSON_IsNumber(channel) || channel->valuedouble != channel->valueint ||
          channel->valueint < 1 || channel->valueint > BIOEMS_DIRECT_CHANNELS ||
          !cJSON_IsNumber(bus) || bus->valuedouble != bus->valueint ||
          bus->valueint < 1 || bus->valueint > BIOEMS_DIRECT_BUS_COUNT ||
          !cJSON_IsString(rom) || !bioems_direct_rom_parse(rom->valuestring, decoded)) {
        valid = false;
        continue;
      }
      char *slot = direct_map + 17 * (channel->valueint - 1);
      if (*slot != '-') {
        valid = false;
        continue;
      }
      *slot = '0' + bus->valueint;
      memcpy(slot + 1, rom->valuestring, 16);
    }
    bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS];
    if (!bioems_direct_map_parse(direct_map, probes)) valid = false;
  }
  if (valid) {
    char revision_text[16];
    snprintf(revision_text, sizeof(revision_text), "%d", revision->valueint);
    // Publish the binding ID last so no partial mapping can start telemetry.
    valid = nvs_set_text("tele_token", telemetry_token->valuestring) == ESP_OK &&
            nvs_set_text("install_id", installation->valuestring) == ESP_OK &&
            nvs_set_text("device_id", device->valuestring) == ESP_OK &&
            nvs_set_text("site_code", site->valuestring) == ESP_OK &&
            nvs_set_text("site_uuid", site_uuid->valuestring) == ESP_OK &&
            nvs_set_text("tele_topic", telemetry->valuestring) == ESP_OK &&
            nvs_set_text("heart_topic", heartbeat->valuestring) == ESP_OK &&
            nvs_set_text("config_rev", revision_text) == ESP_OK &&
            nvs_set_text("config_sha", checksum->valuestring) == ESP_OK &&
            nvs_set_text("direct_map", direct_map) == ESP_OK &&
            nvs_set_text("bind_schema", "1") == ESP_OK &&
            nvs_set_text("binding_id", binding->valuestring) == ESP_OK;
  }

  cJSON_Delete(root);
  return valid;
}

static bool claim_pairing(const char *code) {
  if (direct_binding_state() != DIRECT_UNBOUND) {
    puts("Existing binding retained. Revoke it and explicitly clear it before pairing again.");
    return false;
  }
  if (!direct_bus_ready || !acquisition_mutex) {
    puts("Direct sensor interface unavailable; pairing was not attempted.");
    return false;
  }
  if (offline_queue_count() || !pending_health_clear_for_pairing()) {
    puts("Prior local history must be preserved before pairing. Archive the old SD and use the controlled clearbinding procedure.");
    return false;
  }
  if (!valid_pairing_code(code)) {
    printf("pairing code must contain exactly 12 digits\n");
    return false;
  }

  char base_url[MAX_URL] = {0};
  if (!nvs_get_text("platform_url", base_url, sizeof(base_url))) {
    printf("platform url not configured; use: setplatform <https://host:port>\n");
    return false;
  }
  if (!nvs_get_text("tls_ca", ca_pem, sizeof(ca_pem))) {
    printf("platform certificate not installed; use USB provisioning\n");
    return false;
  }

  int64_t deadline = esp_timer_get_time() + 20000000;
  bool connected = false;
  do {
    connect_network();
    connected = (runtime_policy.ethernet && bioems_ethernet_ready()) ||
                (runtime_policy.wifi && wifi_events &&
                 (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT));
    if (!connected)
      vTaskDelay(pdMS_TO_TICKS(200));
  } while (!connected && esp_timer_get_time() < deadline);
  if (!connected) {
    printf("network connection failed\n");
    return false;
  }

  if (!bioems_https_origin_valid(base_url)) {
    printf("platform HTTPS origin invalid\n");
    return false;
  }

  char uid[33];
  hardware_uid(uid);

  cJSON *payload = cJSON_CreateObject();
  cJSON_AddStringToObject(payload, "pairing_code", code);
  cJSON_AddStringToObject(payload, "hardware_uid", uid);
  cJSON_AddStringToObject(payload, "firmware_version", BIOEMS_FIRMWARE_VERSION);
  cJSON_AddStringToObject(payload, "protocol_version", BIOEMS_PROTOCOL_VERSION);
  cJSON_AddNumberToObject(payload, "binding_schema_version", BIOEMS_BINDING_SCHEMA_VERSION);
  char *json = cJSON_PrintUnformatted(payload);

  char url[MAX_URL + 48];
  snprintf(url, sizeof(url), "%s/api/v1/device-pairing/claim", base_url);

  http_buffer_t response = {0};
  esp_http_client_config_t config = {
      .url = url,
      .event_handler = http_event,
      .user_data = &response,
      .timeout_ms = 15000,
      .cert_pem = ca_pem,
      /* Validate the provisioned certificate and the URL's DNS/IP identity. */
      .skip_cert_common_name_check = false,
  };
  esp_http_client_handle_t client = esp_http_client_init(&config);
  esp_http_client_set_method(client, HTTP_METHOD_POST);
  esp_http_client_set_header(client, "Content-Type", "application/json");
  esp_http_client_set_post_field(client, json, (int)strlen(json));

  esp_err_t result = esp_http_client_perform(client);
  int status = result == ESP_OK ? esp_http_client_get_status_code(client) : 0;

  bool paired = false;
  if (result == ESP_OK && status == 201 && response.data) {
    paired = persist_pairing_response(response.data);
  } else {
    printf("pairing rejected: transport=%s status=%d response=%s\n", esp_err_to_name(result),
           status, response.data ? response.data : "");
  }

  esp_http_client_cleanup(client);
  cJSON_free(json);
  cJSON_Delete(payload);
  free(response.data);

  if (paired) {
    runtime_policy_init();
    if (storage_ready && !bioems_sms_worker_ready() && !bioems_sms_worker_init())
      ESP_LOGW(TAG, "SMS_FAILOVER_WORKER_NOT_READY: verify SD journal and SIM800L");
    printf("pairing successful; pairing code was not stored\n");
  } else if (status == 201) {
    printf("pairing response could not be persisted\n");
  }
  return paired;
}

static void print_status(void) {
  char uid[33];
  hardware_uid(uid);
  char binding[MAX_NVS_TEXT] = {0};
  char installation[MAX_NVS_TEXT] = {0};
  char device[MAX_NVS_TEXT] = {0};
  char site[MAX_NVS_TEXT] = {0};
  char config_rev[16] = {0}, config_sha[65] = {0};
  direct_binding_state_t state = direct_binding_state();
  bool paired = state == DIRECT_BOUND && nvs_get_text("binding_id", binding, sizeof(binding));

  printf("BIO-EMS Site Controller\n");
  printf("  network-mode: automatic-priority\n");
  printf("  active-transport: %s\n", active_transport);
  printf("  model: %s\n", BIOEMS_CONTROLLER_MODEL);
  printf("  firmware: %s\n", BIOEMS_FIRMWARE_VERSION);
  printf("  acquisition: %s\n", BIOEMS_DIRECT_PROFILE);
  bioems_update_status();
  printf("  tls-identity-validation: REQUIRED\n");
  printf("  secure-boot-enabled: %s\n", esp_secure_boot_enabled() ? "true" : "false");
  printf("  flash-encryption-enabled: %s\n", esp_flash_encryption_enabled() ? "true" : "false");
  printf("  protocol: %s\n", BIOEMS_PROTOCOL_VERSION);
  printf("  binding-schema: %d\n", BIOEMS_BINDING_SCHEMA_VERSION);
  printf("  hardware-uid: %s\n", uid);
  printf("  state: %s\n", paired ? "PAIRED" :
         state == DIRECT_BINDING_INVALID ? "INVALID_DIRECT_BINDING" : "PAIRING_MODE");

  if (paired) {
    nvs_get_text("install_id", installation, sizeof(installation));
    nvs_get_text("device_id", device, sizeof(device));
    nvs_get_text("site_code", site, sizeof(site));
    printf("  platform-binding-id: %s\n", binding);
    printf("  installation-id: %s\n", installation);
    printf("  device-id: %s\n", device);
    printf("  site-code: %s\n", site);
    if (nvs_get_text("config_rev", config_rev, sizeof(config_rev)) && config_rev[0])
      printf("  configuration-revision: %s\n", config_rev);
    if (nvs_get_text("config_sha", config_sha, sizeof(config_sha)) && config_sha[0])
      printf("  configuration-checksum: %s\n", config_sha);
  }
}

static void clear_binding(void) {
  if (!acquisition_mutex || xSemaphoreTake(acquisition_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
    puts("Binding not cleared: acquisition is busy; retry during maintenance");
    return;
  }
  if (bioems_sd_is_mounted()) {
    puts("Binding not cleared: power OFF, preserve and remove the prior SD card, and restart without it");
    goto release;
  }

  nvs_handle_t handle;
  if (nvs_open("bioems", NVS_READWRITE, &handle) != ESP_OK) {
    puts("Binding not cleared: configuration storage unavailable");
    goto release;
  }
  if (!archive_pending_health(handle)) {
    puts("Binding not cleared: pending health history could not be archived intact; service backup required");
    nvs_close(handle);
    goto release;
  }

  const char *keys[] = {
      // Remove the active binding ID last. A failed cutover must never silently
      // pair on top of an existing binding or an unarchived active journal.
      "tele_token", "install_id", "device_id", "site_code", "site_uuid", "tele_topic",
      "heart_topic", "config_rev", "config_sha", "bind_schema", "direct_map", HEALTH_JOURNAL_KEY,
      "binding_id",
  };
  bool ok = true;
  for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
    esp_err_t err = nvs_erase_key(handle, keys[i]);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
      ok = false;
      break;
    }
  }
  if (nvs_commit(handle) != ESP_OK) ok = false;
  nvs_close(handle);
  bioems_sms_worker_set_primary_available(true);
  bioems_alarm_config_clear();
  bioems_alarm_engine_clear();
  local_alarm_engine_ready = false;
  if (ok)
    puts("local binding cleared; preserved history remains archived; backend binding must be revoked separately by System Owner");
  else
    puts("Binding clear incomplete: do not recommission before verifying retained state and service recovery");
release:
  xSemaphoreGive(acquisition_mutex);
}

static bool runtime_exchange(const char *binding, const char *type, const char *body, cJSON **response_out) {
  if (response_out) *response_out = NULL;
  char active[40], token[65], base[MAX_URL], certificate[MAX_CA_PEM];
  bool bench = false;
#ifdef BIOEMS_NETWORK_BENCH
  bench = atomic_load(&bench_running) && !strcmp(binding, BENCH_BINDING) && !strcmp(type, "bench-sample");
  if (bench) strlcpy(token, bench_token, sizeof(token));
#endif
  if (!bench && (!nvs_get_text("binding_id", active, sizeof(active)) || strcmp(binding, active) ||
      !nvs_get_text("tele_token", token, sizeof(token))))
    return false;
  uint32_t random[4];
  esp_fill_random(random, sizeof(random));
  char id[33];
  snprintf(id, sizeof(id), "%08lx%08lx%08lx%08lx", (unsigned long)random[0],
           (unsigned long)random[1], (unsigned long)random[2], (unsigned long)random[3]);
  cJSON *message = cJSON_CreateObject(), *payload = cJSON_Parse(body);
  if (!message || !payload) {
    cJSON_Delete(message);
    cJSON_Delete(payload);
    return false;
  }
  cJSON_AddStringToObject(message, "id", id);
  cJSON_AddStringToObject(message, "type", type);
  cJSON_AddItemToObject(message, "payload", payload);
  char *plain = cJSON_PrintUnformatted(message);
  cJSON_Delete(message);
  char *encrypted = malloc(4096), *response = malloc(4096), *decrypted = malloc(2048);
  bool ok = false;
  if (!plain || !encrypted || !response || !decrypted ||
      (!bench && !relay_encrypt(binding, token, plain, encrypted, 4096)))
    goto finish;
  static int64_t retry_after[2], ready_since[2];
  int64_t now = esp_timer_get_time();
  bool ready[2] = {runtime_policy.ethernet && bioems_ethernet_ready(),
                   runtime_policy.wifi && wifi_events &&
                       (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT)};
  for (int i = 0; i < 2; i++) {
    if (!ready[i])
      ready_since[i] = 0;
    else if (!ready_since[i])
      ready_since[i] = now;
  }
  for (int path = 0; path < 3 && !ok; path++) {
    // A changed/enabled Wi-Fi path must itself authenticate before committing credentials.
    if (!bench && runtime_policy_requires_wifi_test() && path != 1) continue;
    bool delivered = false;
    response[0] = 0;
    if (path < 2) {
      if (!ready[path] || now < retry_after[path])
        continue;
      int active_rank = !strcmp(active_transport, "ethernet")    ? 0
                        : !strcmp(active_transport, "wifi")      ? 1
                        : !strcmp(active_transport, "bluetooth") ? 2
                                                                 : 3;
      bool lower_working =
          active_rank < 2 ? ready[active_rank] : active_rank == 2 && bioems_ble_ready();
      // Require 10 seconds of link stability before upgrading an already working lower-priority
      // path.
      if (lower_working && path < active_rank && now - ready_since[path] < 10000000)
        continue;
#ifdef BIOEMS_NETWORK_BENCH
      if (bench) {
        strlcpy(base, bench_origin, sizeof(base));
        strlcpy(certificate, bench_cert, sizeof(certificate));
      } else
#endif
      if (!nvs_get_text("platform_url", base, sizeof(base)) ||
          !nvs_get_text("tls_ca", certificate, sizeof(certificate))) continue;
      if (!bioems_https_origin_valid(base))
        continue;
      struct ifreq interface = {0};
      esp_netif_t *netif = path == 0 ? bioems_ethernet_netif() : wifi_netif;
      if (!netif || esp_netif_get_netif_impl_name(netif, interface.ifr_name) != ESP_OK)
        continue;
#ifdef BIOEMS_NETWORK_BENCH
      if (bench) {
        esp_netif_ip_info_t ip = {0};
        if (esp_netif_get_ip_info(netif, &ip) != ESP_OK || !ip.ip.addr) continue;
        char ip_text[16];
        snprintf(ip_text, sizeof(ip_text), IPSTR, IP2STR(&ip.ip));
        cJSON *frame = cJSON_Parse(plain);
        if (!frame) continue;
        cJSON_AddStringToObject(frame, "path", path == 0 ? "ethernet" : "wifi");
        cJSON_AddStringToObject(frame, "sourceIp", ip_text);
        char *wire = cJSON_PrintUnformatted(frame);
        cJSON_Delete(frame);
        bool encoded = wire && relay_encrypt(binding, token, wire, encrypted, 4096);
        free(wire);
        if (!encoded) continue;
      }
#endif
      char url[MAX_URL + 64];
      snprintf(url, sizeof(url), "%s/api/v1/controller-runtime/exchange", base);
      http_buffer_t buffer = {0};
      esp_http_client_config_t config = {.url = url,
                                         .cert_pem = certificate,
                                         .timeout_ms = 2000,
                                         .skip_cert_common_name_check = false,
                                         .event_handler = http_event,
                                         .user_data = &buffer,
                                         .if_name = &interface};
      esp_http_client_handle_t client = esp_http_client_init(&config);
      if (!client)
        continue;
      esp_http_client_set_method(client, HTTP_METHOD_POST);
      esp_http_client_set_header(client, "Content-Type", "application/json");
      esp_http_client_set_post_field(client, encrypted, strlen(encrypted));
      delivered = esp_http_client_perform(client) == ESP_OK &&
                  esp_http_client_get_status_code(client) == 200 && buffer.data &&
                  buffer.length < 4096;
      if (delivered)
        strcpy(response, buffer.data);
      free(buffer.data);
      esp_http_client_cleanup(client);
    } else if (runtime_policy.bluetooth) {
#ifdef BIOEMS_NETWORK_BENCH
      if (bench) {
        cJSON *frame = cJSON_Parse(plain);
        if (!frame) continue;
        cJSON_AddStringToObject(frame, "path", "bluetooth");
        char *wire = cJSON_PrintUnformatted(frame);
        cJSON_Delete(frame);
        bool encoded = wire && relay_encrypt(binding, token, wire, encrypted, 4096);
        free(wire);
        if (!encoded) continue;
      }
#endif
      delivered = bioems_ble_exchange(encrypted, response, 4096);
    }
    if (delivered && relay_decrypt(binding, token, response, decrypted, 2048)) {
      cJSON *ack = cJSON_Parse(decrypted), *received = ack ? cJSON_GetObjectItem(ack, "id") : NULL;
      cJSON *accepted = ack ? cJSON_GetObjectItem(ack, "accepted") : NULL;
      ok = cJSON_IsString(received) && !strcmp(received->valuestring, id) && cJSON_IsTrue(accepted);
      if (ok && response_out) {
        *response_out = cJSON_Duplicate(ack, true);
        if (!*response_out) ok = false;
      }
      if (ok) {
        active_transport = path == 0 ? "ethernet" : path == 1 ? "wifi" : "bluetooth";
#ifdef BIOEMS_NETWORK_BENCH
        if (bench) {
          strlcpy(bench_last_ack, id, sizeof(bench_last_ack));
          printf("\nNET_BENCH_ACK:%s:%s\n", active_transport, id);
          cJSON_Delete(ack);
          break;
        }
#endif
        primary_unavailable_since_us = 0;
        bioems_sms_worker_set_primary_available(true);
        const cJSON *site_uuid = cJSON_GetObjectItemCaseSensitive(ack, "siteUuid");
        if (cJSON_IsString(site_uuid) && strlen(site_uuid->valuestring) == 36 &&
            nvs_set_text("site_uuid", site_uuid->valuestring) != ESP_OK)
          ESP_LOGW(TAG, "SITE_UUID_PERSIST_FAILED");
        runtime_policy_confirm(path == 1);
        runtime_policy_offer(ack);
        cJSON *epoch = cJSON_GetObjectItem(ack, "epoch");
        if (cJSON_IsNumber(epoch) && epoch->valuedouble >= 1760000000 &&
            epoch->valuedouble <= 4102444800 && !atomic_load(&server_time_synced))
          if (sync_clock((time_t)epoch->valuedouble))
            atomic_store(&server_time_synced, true);
      }
      cJSON_Delete(ack);
    }
    if (path < 2)
      retry_after[path] = ok ? 0 : now + 15000000;
  }
finish:
  if (!ok) {
    active_transport = "offline";
    if (!bench) {
      if (!primary_unavailable_since_us) primary_unavailable_since_us = esp_timer_get_time();
      bioems_sms_worker_set_primary_available(false);
    }
  }
  free(plain);
  free(encrypted);
  free(response);
  free(decrypted);
  return ok;
}
static bool send_sample(const char *binding, const char *body) {
  return runtime_exchange(binding, "sample", body, NULL);
}

static void replay_samples(void) {
  // Bound replay per cycle so live acquisition is never starved by a long backlog.
  for (int batch = 0;
       runtime_policy.automaticReplay && storage_ready && network_ready() && batch < 8; batch++) {
    char record[OFFLINE_RECORD_MAX];
    int result = offline_queue_peek(record, sizeof(record));
    if (!result)
      return;
    if (result < 0) {
      storage_ready = false;
      ESP_LOGE(TAG, "STORAGE_CORRUPT: replay stopped; preserve card for recovery");
      return;
    }
    cJSON *root = cJSON_Parse(record);
    cJSON *binding = root ? cJSON_GetObjectItemCaseSensitive(root, "binding") : NULL;
    cJSON *payload = root ? cJSON_GetObjectItemCaseSensitive(root, "payload") : NULL;
    if (!cJSON_IsString(binding) || !cJSON_IsObject(payload)) {
      cJSON_Delete(root);
      storage_ready = false;
      ESP_LOGE(TAG, "STORAGE_CORRUPT: invalid envelope");
      return;
    }
    cJSON_ReplaceItemInObject(payload, "mode", cJSON_CreateString("REPLAY"));
    char *body = cJSON_PrintUnformatted(payload);
    bool accepted = body && send_sample(binding->valuestring, body);
    free(body);
    cJSON_Delete(root);
    if (!accepted)
      return;
    if (!offline_queue_ack()) {
      storage_ready = false;
      ESP_LOGE(TAG, "STORAGE_ACK_FAILED");
      return;
    }
    atomic_store(&queued_records, offline_queue_count());
  }
}

static void deliver_or_store(const char *readings) {
  char binding[40];
  if (!nvs_get_text("binding_id", binding, sizeof(binding)))
    return;
  wifi_ap_record_t ap = {0};
  int signal = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
  bool trusted = atomic_load(&clock_trusted);
  char timestamp[32] = {0}, body[512];
  if (trusted) {
    struct timeval now;
    gettimeofday(&now, NULL);
    struct tm utc;
    gmtime_r(&now.tv_sec, &utc);
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", &utc);
    size_t used = strlen(timestamp);
    snprintf(timestamp + used, sizeof(timestamp) - used, ".%03ldZ", (long)(now.tv_usec / 1000));
  }
  // Without current-boot time sync, only live server-timestamped delivery is safe.
  if (trusted)
    snprintf(body, sizeof(body),
             "{\"timestamp\":\"%s\",\"mode\":\"LIVE\",\"signal\":%d,\"sensors\":[%s]}", timestamp,
             signal, readings);
  else
    snprintf(body, sizeof(body), "{\"signal\":%d,\"sensors\":[%s]}", signal, readings);
  cJSON *sample = cJSON_Parse(body);
  unsigned char rnd[16];
  char sample_id[33];
  esp_fill_random(rnd, sizeof(rnd));
  for (int i = 0; i < 16; i++)
    snprintf(sample_id + i * 2, 3, "%02x", rnd[i]);
  cJSON_AddStringToObject(sample, "sampleId", sample_id);
  char *identified = cJSON_PrintUnformatted(sample);
  cJSON_Delete(sample);
  if (!identified || strlen(identified) >= sizeof(body)) {
    free(identified);
    return;
  }
  strcpy(body, identified);
  free(identified);
  bool queued = false;
  bool was_empty = offline_queue_count() == 0;
  if (trusted && runtime_policy.offlineStorage && sd_queue_allows_binding(binding)) {
    char record[OFFLINE_RECORD_MAX];
    snprintf(record, sizeof(record), "{\"binding\":\"%s\",\"payload\":%s}", binding, body);
    queued = offline_queue_append(record);
    if (!queued) {
      if (offline_queue_count() < CONFIG_BIOEMS_SD_QUEUE_RECORDS)
        storage_ready = false;
      ESP_LOGE(TAG, "STORAGE_WRITE_FAILED_OR_FULL");
    }
    atomic_store(&queued_records, offline_queue_count());
  }
  if (send_sample(binding, body)) {
    if (queued && was_empty && offline_queue_ack())
      atomic_store(&queued_records, offline_queue_count());
    return;
  }
  if (!queued)
    ESP_LOGE(TAG, "SAMPLE_NOT_RETAINED: storage disabled/unavailable or time untrusted");
}

static void report_health(void);

// A small independent NVS journal preserves power/card transitions when the SD is unavailable.
// Never overwrite unacknowledged events. Full journal is an explicit fault, not silent success.
static void report_health(void) {
  char binding[40];
  if (!nvs_get_text("binding_id", binding, sizeof(binding)))
    return;
  if (!atomic_load(&clock_trusted) && !runtime_exchange(binding, "status", "{}", NULL))
    return;
  unsigned disk = 0;
  bool healthy = storage_ready && bioems_sd_usage(&disk);
  if (storage_ready && !healthy)
    storage_ready = false;
  static int64_t remount_at;
  if (!storage_ready && runtime_policy.offlineStorage && esp_timer_get_time() > remount_at) {
    remount_at = esp_timer_get_time() + 30000000;
    storage_ready = bioems_sd_mount();
    healthy = storage_ready && bioems_sd_usage(&disk);
  }
  if (healthy) {
    unsigned queue_percent =
        (unsigned)((uint64_t)offline_queue_count() * 100 / CONFIG_BIOEMS_SD_QUEUE_RECORDS);
    if (queue_percent > disk)
      disk = queue_percent;
    if (disk > 100)
      disk = 100;
  }
  if (healthy && !sd_queue_allows_binding(binding)) {
    healthy = false;
    ESP_LOGW(TAG, "SD_HISTORY_HELD: wrong binding or unreadable head; preserve card, live delivery only");
  }
  cJSON *health = cJSON_CreateObject();
  time_t now = time(NULL);
  struct tm utc;
  gmtime_r(&now, &utc);
  char timestamp[32];
  strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", &utc);
  cJSON_AddStringToObject(health, "timestamp", timestamp);
  cJSON_AddNumberToObject(health, "networkSettingsVersion", 1);
  cJSON_AddNumberToObject(health, "appliedRevision", runtime_policy_applied_revision());
  if (runtime_policy_error())
    cJSON_AddStringToObject(health, "policyError", runtime_policy_error());
  cJSON_AddStringToObject(health, "transport", active_transport);
  cJSON_AddStringToObject(health, "storage",
                          !runtime_policy.offlineStorage ? "disabled"
                          : healthy                      ? "ready"
                                                         : "fault");
  if (healthy)
    cJSON_AddNumberToObject(health, "storageUsedPercent", disk);
  else
    cJSON_AddNullToObject(health, "storageUsedPercent");
  cJSON_AddNumberToObject(health, "queued", offline_queue_count());
  bool sms_config_ready = local_alarm_engine_ready && bioems_alarm_config_ready();
  bool sms_alarm_state_ready = bioems_alarm_engine_ready();
  cJSON_AddBoolToObject(health, "smsFailoverConfigReady", sms_config_ready);
  cJSON_AddBoolToObject(health, "smsFailoverAlarmStateReady", sms_alarm_state_ready);
  const cJSON *alarm_bundle = bioems_alarm_config_bundle();
  const cJSON *sms_policy = alarm_bundle ? cJSON_GetObjectItemCaseSensitive(alarm_bundle, "sms_failover") : NULL;
  cJSON_AddBoolToObject(health, "smsFailoverEnabled",
      sms_config_ready && sms_alarm_state_ready &&
      cJSON_IsTrue(cJSON_GetObjectItem(sms_policy, "enabled")));
  cJSON_AddBoolToObject(health, "smsWorkerReady", bioems_sms_worker_ready());
  cJSON_AddBoolToObject(health, "smsFailoverJournalReady", bioems_sms_journal_ready());
  cJSON_AddNumberToObject(health, "smsFailoverJournalRecords", bioems_sms_journal_count());
  cJSON_AddNumberToObject(health, "smsFailoverJournalCapacity", bioems_sms_journal_capacity());
  cJSON_AddNumberToObject(health, "smsFailoverConfigVersion",
      sms_config_ready ? bioems_alarm_config_version() : 0);
  const char *config_checksum = bioems_alarm_config_checksum();
  if (sms_config_ready && config_checksum && config_checksum[0])
    cJSON_AddStringToObject(health, "smsFailoverConfigChecksum", config_checksum);
  else
    cJSON_AddNullToObject(health, "smsFailoverConfigChecksum");
  cJSON_AddNumberToObject(health, "primaryOutageSeconds",
      primary_unavailable_since_us > 0 && esp_timer_get_time() >= primary_unavailable_since_us
        ? (esp_timer_get_time() - primary_unavailable_since_us) / 1000000 : 0);
  runtime_power_read(health);
  char signature[80];
  cJSON *mains = cJSON_GetObjectItem(health, "mains"),
        *battery = cJSON_GetObjectItem(health, "batteryLow");
  snprintf(signature, sizeof(signature), "%s:%d:%d:%d:%d:%d", binding, healthy,
           cJSON_IsNull(mains) ? -1 : cJSON_IsTrue(mains),
           cJSON_IsNull(battery) ? -1 : cJSON_IsTrue(battery),
           healthy && disk >= (unsigned)runtime_policy.storageWarningPercent,
           runtime_policy.offlineStorage);
  static char previous[80];
  char *raw = malloc(12288);
  if (!raw) {
    cJSON_Delete(health);
    return;
  }
  cJSON *journal =
      nvs_get_text("health_journal", raw, 12288) ? cJSON_Parse(raw) : cJSON_CreateArray();
  if (!cJSON_IsArray(journal)) {
    ESP_LOGE(TAG, "HEALTH_JOURNAL_CORRUPT: preserve NVS for recovery");
    free(raw);
    cJSON_Delete(journal);
    cJSON_Delete(health);
    return;
  }
  if (strcmp(previous, signature)) {
    if (cJSON_GetArraySize(journal) < 24) {
      cJSON *event = cJSON_CreateObject();
      cJSON_AddStringToObject(event, "binding", binding);
      cJSON_AddItemToObject(event, "payload", cJSON_Duplicate(health, true));
      cJSON_AddItemToArray(journal, event);
      char *saved = cJSON_PrintUnformatted(journal);
      if (saved && strlen(saved) < 12288 && nvs_set_text("health_journal", saved) == ESP_OK)
        strcpy(previous, signature);
      else
        ESP_LOGE(TAG, "HEALTH_JOURNAL_WRITE_FAILED");
      free(saved);
    } else
      ESP_LOGE(TAG, "HEALTH_JOURNAL_FULL: unacknowledged events preserved; service required");
  }
  bool flushed = true;
  // Bounded journal replay; current health follows only after historical transitions are
  // acknowledged.
  for (int i = 0; i < 3 && cJSON_GetArraySize(journal); i++) {
    cJSON *event = cJSON_GetArrayItem(journal, 0), *owner = cJSON_GetObjectItem(event, "binding");
    char *body = cJSON_PrintUnformatted(cJSON_GetObjectItem(event, "payload"));
    bool accepted = cJSON_IsString(owner) && !strcmp(owner->valuestring, binding) && body &&
                    runtime_exchange(binding, "health", body, NULL);
    free(body);
    if (!accepted) {
      flushed = false;
      break;
    }
    cJSON_DeleteItemFromArray(journal, 0);
    char *saved = cJSON_PrintUnformatted(journal);
    if (!saved || nvs_set_text("health_journal", saved) != ESP_OK) {
      free(saved);
      flushed = false;
      break;
    }
    free(saved);
  }
  if (flushed && !cJSON_GetArraySize(journal)) {
    char *body = cJSON_PrintUnformatted(health);
    if (body)
      runtime_exchange(binding, "health", body, NULL);
    free(body);
  }
  cJSON_Delete(journal);
  free(raw);
  cJSON_Delete(health);
}

static void sync_offline_alarm_config(void) {
  static int64_t retry_at;
  int64_t now = esp_timer_get_time();
  if (!storage_ready || !network_ready() || now < retry_at) return;
  char binding[40], site_uuid[40], device_id[100];
  if (!nvs_get_text("binding_id", binding, sizeof(binding)) || !sd_queue_allows_binding(binding) ||
      !nvs_get_text("site_uuid", site_uuid, sizeof(site_uuid)) ||
      !nvs_get_text("device_id", device_id, sizeof(device_id))) return;
  bioems_alarm_config_init(site_uuid, device_id);
  bool complete = false;
  for (int chunk_index = 0; chunk_index < 64 && network_ready(); chunk_index++) {
    char payload[64];
    snprintf(payload, sizeof(payload), "{\"offset\":%u}", (unsigned)bioems_alarm_config_next_offset());
    cJSON *ack = NULL;
    if (!runtime_exchange(binding, "alarm_config", payload, &ack)) {
      cJSON_Delete(ack);
      break;
    }
    const cJSON *chunk = ack ? cJSON_GetObjectItemCaseSensitive(ack, "offlineAlarmConfigChunk") : NULL;
    bioems_config_chunk_result_t result = bioems_alarm_config_accept_chunk(chunk);
    cJSON_Delete(ack);
    if (result == BIOEMS_CONFIG_CHUNK_REJECTED) {
      ESP_LOGE(TAG, "OFFLINE_ALARM_CONFIG_REJECTED: last acknowledged configuration retained");
      bioems_alarm_config_reset_transfer();
      break;
    }
    if (result == BIOEMS_CONFIG_CHUNK_COMPLETE) {
      complete = true;
      break;
    }
  }
  retry_at = esp_timer_get_time() + (complete ? 60000000 : 15000000);
  if (complete && bioems_alarm_config_ready()) {
    local_alarm_engine_ready = bioems_alarm_engine_init(bioems_alarm_config_bundle());
    if (local_alarm_engine_ready)
      ESP_LOGI(TAG, "OFFLINE_ALARM_CONFIG_APPLIED: revision=%u", bioems_alarm_config_version());
    else
      ESP_LOGE(TAG, "OFFLINE_ALARM_STATE_NOT_PERSISTED: SMS failover disabled");
  }
  else if (!bioems_alarm_config_ready())
    ESP_LOGW(TAG, "OFFLINE_ALARM_CONFIG_NOT_READY: no verified applied configuration");
}

static bool sms_idempotency_key(const char *event_id, unsigned position,
                                  const char *recipient_uuid, bool recovery, char output[65]) {
  char material[160];
  if (recovery)
    snprintf(material, sizeof(material), "%s:RECOVERY:%s", event_id, recipient_uuid);
  else
    snprintf(material, sizeof(material), "%s:%u:%s", event_id, position, recipient_uuid);
  unsigned char digest[32];
  static const char hex[] = "0123456789abcdef";
  if (mbedtls_sha256((const unsigned char *)material, strlen(material), digest, 0)) return false;
  for (int i = 0; i < 32; i++) {
    output[i * 2] = hex[digest[i] >> 4];
    output[i * 2 + 1] = hex[digest[i] & 15];
  }
  output[64] = 0;
  return true;
}

static const cJSON *alarm_sms_target(const cJSON *targets, const char *recipient_uuid) {
  const cJSON *target = NULL;
  cJSON_ArrayForEach(target, targets) {
    const cJSON *uuid = cJSON_GetObjectItemCaseSensitive(target, "recipient_uuid");
    if (cJSON_IsString(uuid) && !strcmp(uuid->valuestring, recipient_uuid)) return target;
  }
  return NULL;
}

static bool target_has_severity(const cJSON *target, const char *severity) {
  const cJSON *severities = cJSON_GetObjectItemCaseSensitive(target, "eligible_severities");
  const cJSON *item = NULL;
  cJSON_ArrayForEach(item, severities)
    if (cJSON_IsString(item) && !strcmp(item->valuestring, severity)) return true;
  return false;
}

static void enqueue_alarm_sms_target(const bioems_alarm_event_t *event, const cJSON *target,
                                     unsigned position, bool recovery) {
  const cJSON *uuid = cJSON_GetObjectItemCaseSensitive(target, "recipient_uuid");
  const cJSON *phone = cJSON_GetObjectItemCaseSensitive(target, "sms_address");
  if (!cJSON_IsString(uuid) || !cJSON_IsString(phone)) return;
  char parent_alert_key[65], key[65];
  if (!sms_idempotency_key(event->event_id, position, uuid->valuestring, false,
                           parent_alert_key)) return;
  if (recovery) {
    bioems_sms_journal_status_t status;
    if (!bioems_sms_journal_get_status(parent_alert_key, &status)) return;
    if (status != BIOEMS_SMS_JOURNAL_QUEUED &&
        status != BIOEMS_SMS_JOURNAL_SUBMITTING &&
        status != BIOEMS_SMS_JOURNAL_MODEM_ACCEPTED) return;
    if (!sms_idempotency_key(event->event_id, 0, uuid->valuestring, true, key)) return;
  } else {
    strlcpy(key, parent_alert_key, sizeof(key));
  }
  char timestamp[24] = "TIME-UNKNOWN";
  time_t event_time = recovery ? time(NULL) : (time_t)event->activated_at_epoch;
  if (atomic_load(&clock_trusted) && event_time > 0) {
    struct tm utc;
    if (gmtime_r(&event_time, &utc)) strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%MZ", &utc);
  }
  char message[161];
  if (recovery)
    snprintf(message, sizeof(message), "BIO-EMS RECOVERY CH%u %.1fC %s EVT%.8s",
             event->channel, event->value_celsius, timestamp, event->event_id);
  else
    snprintf(message, sizeof(message), "BIO-EMS %s CH%u %.1fC %s EVT%.8s",
             event->severity, event->channel, event->value_celsius, timestamp, event->event_id);
  if (recovery)
    bioems_sms_worker_enqueue_recovery(key, parent_alert_key, uuid->valuestring, phone->valuestring,
                                       message);
  else
    bioems_sms_worker_enqueue(key, uuid->valuestring, phone->valuestring, message);
}

static void process_local_alarm_sms(const bioems_alarm_event_t *event) {
  if (!event || (!event->active && !event->recovered) || !bioems_alarm_config_ready() ||
      !bioems_alarm_engine_ready() || !bioems_sms_worker_ready() ||
      !primary_unavailable_since_us) return;
  const cJSON *bundle = bioems_alarm_config_bundle();
  const cJSON *policy = cJSON_GetObjectItemCaseSensitive(bundle, "sms_failover");
  const cJSON *targets = cJSON_GetObjectItemCaseSensitive(bundle, "sms_targets");
  const cJSON *steps = cJSON_GetObjectItemCaseSensitive(bundle, "critical_escalation_steps");
  const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(policy, "enabled");
  const cJSON *outage_delay = cJSON_GetObjectItemCaseSensitive(policy, "primary_unavailable_after_seconds");
  int64_t outage_us = esp_timer_get_time() - primary_unavailable_since_us;
  if (!cJSON_IsTrue(enabled) || !cJSON_IsNumber(outage_delay) ||
      outage_us < (int64_t)outage_delay->valueint * 1000000) return;

  if (!strcmp(event->severity, "WARNING")) {
    const cJSON *target = NULL;
    cJSON_ArrayForEach(target, targets) {
      if (!target_has_severity(target, "WARNING")) continue;
      enqueue_alarm_sms_target(event, target, 0, event->recovered);
    }
    return;
  }

  const cJSON *step = NULL;
  cJSON_ArrayForEach(step, steps) {
    const cJSON *position = cJSON_GetObjectItemCaseSensitive(step, "position");
    const cJSON *delay = cJSON_GetObjectItemCaseSensitive(step, "delay_seconds");
    const cJSON *recipient = cJSON_GetObjectItemCaseSensitive(step, "recipient_uuid");
    if (!cJSON_IsNumber(position) || !cJSON_IsNumber(delay) ||
        !cJSON_IsString(recipient) ||
        (!event->recovered && event->active_seconds < (unsigned)delay->valueint)) continue;
    const cJSON *target = alarm_sms_target(targets, recipient->valuestring);
    if (!target || !target_has_severity(target, "CRITICAL")) continue;
    enqueue_alarm_sms_target(event, target, (unsigned)position->valueint, event->recovered);
  }
}

static void poll_direct_probes(void) {
  bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS];
  if (!direct_bus_ready || !read_direct_map(probes) || !bioems_direct_read(probes, BIOEMS_DIRECT_CHANNELS)) {
    ESP_LOGW(TAG, "DIRECT_DS18B20_MAP_OR_BUS_UNAVAILABLE");
    return;
  }
  // Preserve the existing small transport/offline records (up to four readings).
  for (unsigned start = 0; start < BIOEMS_DIRECT_CHANNELS; start += 4) {
    char readings[256] = {0};
    size_t used = 0;
    for (unsigned i = start; i < start + 4; ++i) {
      const bioems_direct_probe_t *p = &probes[i];
      if (!p->bus) continue;
      if (p->status != DIRECT_OK) {
        ESP_LOGW(TAG, "Direct channel %u bus %u sensor status %u", i + 1, p->bus, p->status);
        continue;
      }
      bioems_alarm_event_t alarm_event;
      if (bioems_alarm_engine_evaluate(i + 1, p->value, esp_timer_get_time(),
                                       atomic_load(&clock_trusted) ? (int64_t)time(NULL) : 0,
                                       &alarm_event) && alarm_event.recovered)
        process_local_alarm_sms(&alarm_event);
      int written = snprintf(readings + used, sizeof(readings) - used,
                             "%s{\"channel\":%u,\"value\":%.4f}", used ? "," : "", i + 1, p->value);
      if (written > 0 && (size_t)written < sizeof(readings) - used)
        used += written;
    }
    if (used) deliver_or_store(readings);
  }
}

#ifdef BIOEMS_NETWORK_BENCH
static void bench_poll(void) {
  if (esp_timer_get_time() > bench_deadline) {
    atomic_store(&bench_running, false);
    memset(bench_token, 0, sizeof(bench_token));
    memset(bench_password, 0, sizeof(bench_password));
    esp_wifi_stop();
    wifi_running = false;
    bioems_ble_enable(false);
    puts("NET_BENCH_EXPIRED: reset to start another session");
    return;
  }
  connect_network();
  bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS];
  uint8_t status[BIOEMS_DIRECT_BUS_COUNT];
  bool truncated = false;
  size_t count = 0;
  if (!bioems_direct_discover(probes, &count, &truncated, status) || !count || truncated) {
    puts("NET_BENCH_PROBE_INVENTORY_FAILED");
    return;
  }
  char uid[33]; hardware_uid(uid);
  unsigned seq = ++bench_sequence;
  for (unsigned start = 0; start < count; start += 4) {
    cJSON *root = cJSON_CreateObject();
    if (!root) return;
    cJSON_AddStringToObject(root, "hardwareUid", uid);
    cJSON_AddNumberToObject(root, "sequence", seq);
    cJSON_AddStringToObject(root, "previousAck", bench_last_ack);
    cJSON_AddNumberToObject(root, "group", start / 4);
    cJSON_AddNumberToObject(root, "totalProbes", count);
    cJSON_AddNumberToObject(root, "utc", atomic_load(&clock_trusted) ? (double)time(NULL) : 0);
    cJSON *rows = cJSON_AddArrayToObject(root, "probes");
    if (!rows) { cJSON_Delete(root); return; }
    for (unsigned i = start; i < count && i < start + 4; ++i) {
      char rom[17]; bioems_direct_rom_format(probes[i].rom, rom);
      cJSON *row = cJSON_CreateObject();
      if (!row) { cJSON_Delete(root); return; }
      cJSON_AddNumberToObject(row, "bus", probes[i].bus);
      cJSON_AddStringToObject(row, "rom", rom);
      cJSON_AddNumberToObject(row, "status", probes[i].status);
      if (probes[i].status == DIRECT_OK) cJSON_AddNumberToObject(row, "value", probes[i].value);
      cJSON_AddItemToArray(rows, row);
    }
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body) {
      runtime_exchange(BENCH_BINDING, "bench-sample", body, NULL);
      free(body);
    }
  }
}
#endif
static void sensor_poll_task(void *argument) {
  (void)argument;
  while (true) {
    runtime_policy_check_rollback();
#ifdef BIOEMS_NETWORK_BENCH
    bioems_ble_enable(runtime_policy.bluetooth && (!bench_deadline || atomic_load(&bench_running)));
#else
    bioems_ble_enable(runtime_policy.bluetooth);
#endif
    if (xSemaphoreTake(acquisition_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
#ifdef BIOEMS_NETWORK_BENCH
      if (atomic_load(&bench_running)) bench_poll();
      else
#endif
      if (direct_bus_ready && direct_binding_state() == DIRECT_BOUND) {
        connect_network();
        report_health();
        sync_offline_alarm_config();
        poll_direct_probes();
        replay_samples();
        bioems_alarm_event_t active_alarm_events[16];
        unsigned active_alarm_count = bioems_alarm_engine_collect_active(
            esp_timer_get_time(), atomic_load(&clock_trusted) ? (int64_t)time(NULL) : 0,
            active_alarm_events, sizeof(active_alarm_events) / sizeof(active_alarm_events[0]));
        for (unsigned i = 0; i < active_alarm_count; i++)
          process_local_alarm_sms(&active_alarm_events[i]);
      }
      xSemaphoreGive(acquisition_mutex);
    }
    if (runtime_policy.wifi && wifi_events &&
#ifdef BIOEMS_NETWORK_BENCH
        (!bench_deadline || atomic_load(&bench_running)) &&
#endif
        !(xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT))
      esp_wifi_connect();
    vTaskDelay(pdMS_TO_TICKS(5000));
  }
}

static bool add_direct_scan_probe(cJSON *array, const bioems_direct_probe_t *probe, unsigned channel) {
  cJSON *row = cJSON_CreateObject();
  if (!row) return false;
  char rom[17];
  bioems_direct_rom_format(probe->rom, rom);
  if (!cJSON_AddNumberToObject(row, "sensorBus", probe->bus) ||
      !cJSON_AddStringToObject(row, "sensorRom", rom) ||
      (channel && !cJSON_AddNumberToObject(row, "channel", channel)) ||
      !cJSON_AddNumberToObject(row, "status", probe->status) ||
      (probe->status == DIRECT_OK && !cJSON_AddNumberToObject(row, "value", probe->value)) ||
      !cJSON_AddItemToArray(array, row)) {
    cJSON_Delete(row);
    return false;
  }
  return true;
}

static void emit_direct_scan(const char *json) {
  // Start at a clean line even if the interactive prompt or logs preceded us.
  printf("\nBIOEMS_DIRECT_SCAN:%s\n", json);
  fflush(stdout);
}

static void print_direct_scan(void) {
  direct_binding_state_t state = direct_binding_state();
  if (!direct_bus_ready) {
    emit_direct_scan("{\"error\":\"Direct interface unavailable; check firmware pin configuration\"}");
    return;
  }
  if (state == DIRECT_BINDING_INVALID) {
    emit_direct_scan("{\"error\":\"Existing binding has no valid Direct sensor map; use an unbound bench unit or explicitly recommission\"}");
    return;
  }
  bioems_direct_probe_t discovered[BIOEMS_DIRECT_CHANNELS];
  bioems_direct_probe_t mapped[BIOEMS_DIRECT_CHANNELS] = {0};
  size_t count = 0;
  bool truncated = false;
  uint8_t bus_status[BIOEMS_DIRECT_BUS_COUNT];
  if (!bioems_direct_discover(discovered, &count, &truncated, bus_status) ||
      (state == DIRECT_BOUND && (!read_direct_map(mapped) || !bioems_direct_read(mapped, BIOEMS_DIRECT_CHANNELS)))) {
    emit_direct_scan("{\"error\":\"Direct sensor bus busy or configuration invalid\"}");
    return;
  }
  cJSON *root = cJSON_CreateObject();
  if (!root) goto unavailable;
  cJSON *pins = cJSON_AddArrayToObject(root, "busPins");
  cJSON *probes = cJSON_AddArrayToObject(root, "probes");
  cJSON *status = cJSON_AddArrayToObject(root, "busStatus");
  if (!pins || !probes || !status) goto unavailable;
  char uid[33];
  hardware_uid(uid);
  if (!cJSON_AddStringToObject(root, "hardwareUid", uid) ||
      !cJSON_AddStringToObject(root, "acquisition", BIOEMS_DIRECT_PROFILE)) goto unavailable;
  for (unsigned i = 0; i < BIOEMS_DIRECT_BUS_COUNT; ++i) {
    cJSON *pin = cJSON_CreateNumber(bioems_direct_bus_pins[i]);
    cJSON *state = cJSON_CreateNumber(bus_status[i]);
    if (!pin || !state) {
      cJSON_Delete(pin);
      cJSON_Delete(state);
      goto unavailable;
    }
    cJSON_AddItemToArray(pins, pin);
    cJSON_AddItemToArray(status, state);
  }
  unsigned emitted = 0;
  for (unsigned i = 0; i < BIOEMS_DIRECT_CHANNELS; ++i)
    if (mapped[i].bus) {
      if (!add_direct_scan_probe(probes, &mapped[i], i + 1)) goto unavailable;
      ++emitted;
    }
  for (size_t i = 0; i < count; ++i) {
    bool assigned = false;
    for (unsigned j = 0; j < BIOEMS_DIRECT_CHANNELS; ++j)
      if (mapped[j].bus == discovered[i].bus && memcmp(mapped[j].rom, discovered[i].rom, 8) == 0)
        assigned = true;
    if (assigned) continue;
    if (emitted == BIOEMS_DIRECT_CHANNELS) {
      truncated = true;
      break;
    }
    if (!add_direct_scan_probe(probes, &discovered[i], 0)) goto unavailable;
    ++emitted;
  }
  if (!cJSON_AddBoolToObject(root, "truncated", truncated)) goto unavailable;
  char *json = cJSON_PrintUnformatted(root);
  if (!json) goto unavailable;
  emit_direct_scan(json);
  cJSON_free(json);
  cJSON_Delete(root);
  return;

unavailable:
  cJSON_Delete(root);
  emit_direct_scan("{\"error\":\"Could not encode Direct-16 scan\"}");
}

#ifdef BIOEMS_NETWORK_BENCH
static bool bench_command(char *line) {
  if (strncmp(line, "netbench", 8)) return false;
  if (!strcmp(line, "netbenchinfo")) {
    puts("NET_BENCH_BUILD:pilot.15-netbench.1");
    return true;
  }
  bool ok = false;
  if (direct_binding_state() != DIRECT_UNBOUND || bench_deadline || !acquisition_mutex) goto done;
  if (!strcmp(line, "netbenchclear")) {
    memset(bench_cert64, 0, sizeof(bench_cert64));
    memset(bench_cert, 0, sizeof(bench_cert));
    memset(bench_ssid, 0, sizeof(bench_ssid));
    memset(bench_password, 0, sizeof(bench_password));
    ok = true;
  } else if (!strncmp(line, "netbenchca ", 11)) {
    const char *chunk = line + 11;
    if (strlen(chunk) + strlen(bench_cert64) >= sizeof(bench_cert64)) goto done;
    for (const char *c = chunk; *c; ++c)
      if (!isalnum((unsigned char)*c) && *c != '+' && *c != '/' && *c != '=') goto done;
    strcat(bench_cert64, chunk); ok = true;
  } else if (!strncmp(line, "netbenchwifi ", 13)) {
    char *ssid = strtok(line + 13, " "), *password = strtok(NULL, " ");
    size_t a = 0, b = 0;
    if (!ssid || !password) goto done;
    memset(bench_ssid, 0, sizeof(bench_ssid)); memset(bench_password, 0, sizeof(bench_password));
    ok = !mbedtls_base64_decode((unsigned char *)bench_ssid, 32, &a, (unsigned char *)ssid, strlen(ssid)) &&
         !mbedtls_base64_decode((unsigned char *)bench_password, 64, &b, (unsigned char *)password, strlen(password)) &&
         a && a <= 32 && b >= 8 && b <= 63 && strlen(bench_ssid) == a && strlen(bench_password) == b;
    if (!ok) { memset(bench_ssid, 0, sizeof(bench_ssid)); memset(bench_password, 0, sizeof(bench_password)); }
  } else if (!strncmp(line, "netbenchstart ", 14)) {
    char *ip = strtok(line + 14, " "), *token = strtok(NULL, " ");
    struct in_addr addr;
    if (!ip || !token || strlen(token) != 64 || !inet_aton(ip, &addr) || !bench_ssid[0] ||
        !direct_bus_ready || !atomic_load(&clock_trusted) || !storage_ready) goto done;
    uint32_t n = ntohl(addr.s_addr);
    if ((n >> 24) != 10 && (n >> 20) != 0xac1 && (n >> 16) != 0xc0a8) goto done;
    for (const char *c = token; *c; ++c) if (!isxdigit((unsigned char)*c)) goto done;
    size_t cert_len = 0;
    if (mbedtls_base64_decode((unsigned char *)bench_cert, sizeof(bench_cert)-1, &cert_len,
          (unsigned char *)bench_cert64, strlen(bench_cert64)) ||
        cert_len < 100 || !strstr(bench_cert, "-----BEGIN CERTIFICATE-----")) goto done;
    if (xSemaphoreTake(acquisition_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) goto done;
    snprintf(bench_origin, sizeof(bench_origin), "https://%s:8443", ip);
    strlcpy(bench_token, token, sizeof(bench_token));
    bench_deadline = esp_timer_get_time() + 3600LL * 1000000;
    atomic_store(&bench_running, true);
    xSemaphoreGive(acquisition_mutex);
    ok = true;
  }
done:
  puts(ok ? "NET_BENCH_COMMAND_OK" : "NET_BENCH_COMMAND_REJECTED");
  fflush(stdout);
  return true;
}
#endif
static void command_loop(void) {
  bioems_console_line_t input = {0};
  char *line = input.text;
  bool prompt = true;
  unsigned burst = 0;
  printf("bench: directscan | rtc | gsmdiag | gsmtest <+country-number> (sends one SMS)\n");
  printf("commands: status | setwifi <ssid> <password> | setplatform <url> | pair <12-digit-code> "
         "| clearbinding\n");

  while (true) {
    bioems_update_poll();
    if (prompt) {
      fputs("bioems> ", stdout);
      fflush(stdout);
      prompt = false;
    }
    // ESP-IDF's default UART VFS is nonblocking: a temporary empty FIFO is
    // not end-of-command. Poll maintenance as before, even while awaiting input.
    int byte = fgetc(stdin);
    if (byte == EOF) {
      clearerr(stdin);
      burst = 0;
      vTaskDelay(pdMS_TO_TICKS(20) + 1);
      continue;
    }
    bioems_console_result_t result = bioems_console_push(&input, (unsigned char)byte);
    if (++burst == 128) {
      burst = 0;
      vTaskDelay(1);
    }
    if (result == BIOEMS_CONSOLE_MORE)
      continue;
    prompt = true;
    if (result == BIOEMS_CONSOLE_REJECTED) {
      puts("\nInvalid or oversized command discarded");
      continue;
    }

#ifdef BIOEMS_NETWORK_BENCH
    if (bench_command(line)) continue;
    if (bench_deadline && strcmp(line, "status") && strcmp(line, "rtc") &&
        strcmp(line, "storage") && strcmp(line, "directscan")) {
      puts("NET_BENCH: reset before other console operations");
      continue;
    }
#endif
    if (bioems_update_command(line))
      continue;
    if (strcmp(line, "rtc") == 0) {
      time_t epoch = 0;
      bool valid = bioems_rtc_read(&epoch);
      char commissioned[4] = {0};
      bool saved = nvs_get_text("rtc_valid", commissioned, sizeof(commissioned)) &&
                   strcmp(commissioned, "1") == 0;
      printf("RTC readable=%d commissioned=%d UTC=%lld timeTrusted=%d\n", valid, saved,
             valid ? (long long)epoch : 0, atomic_load(&clock_trusted));
      continue;
    }
    if (strcmp(line, "gsmdiag") == 0) {
      bioems_gsm_diagnostics();
      continue;
    }
    if (strncmp(line, "gsmtest ", 8) == 0) {
      if (!bioems_gsm_sms(line + 8, "BIOEMS bench test"))
        printf("SMS not confirmed. Use international phone format and check gsmdiag.\n");
      continue;
    }
    if (strcmp(line, "storage") == 0) {
      printf("SD mounted=%d timeTrusted=%d queued=%u\n", storage_ready, atomic_load(&clock_trusted),
             atomic_load(&queued_records));
      continue;
    }
    if (strcmp(line, "directscan") == 0) {
      print_direct_scan();
      continue;
    }
    if (strcmp(line, "status") == 0) {
      putchar('\n');
      print_status();
      puts("BIOEMS_STATUS_END");
      fflush(stdout);
      continue;
    }
    if (strcmp(line, "clearbinding") == 0) {
      clear_binding();
      continue;
    }
    if (strncmp(line, "setnetwork ", 11) == 0) {
      const char *mode = line + 11;
      if (strcmp(mode, "wifi") && strcmp(mode, "ethernet") && strcmp(mode, "auto")) {
        printf("invalid network mode\n");
        continue;
      }
      if (network_started) {
        printf("reboot required before changing network mode\n");
        continue;
      }
      if (nvs_set_text("network_mode", mode) == ESP_OK)
        printf("network configuration saved\n");
      continue;
    }
    if (strncmp(line, "setwifi ", 8) == 0) {
      char *ssid = strtok(line + 8, " ");
      char *password = strtok(NULL, "");
      if (!ssid || !password) {
        printf("usage: setwifi <ssid> <password>\n");
        continue;
      }
      if (nvs_set_text("wifi_ssid", ssid) == ESP_OK &&
          nvs_set_text("wifi_pass", password) == ESP_OK) {
        printf("wifi configuration saved\n");
      }
      continue;
    }
    if (strncmp(line, "setplatform ", 12) == 0) {
      char *url = line + 12;
      if (!bioems_https_origin_valid(url)) {
        printf("invalid platform url\n");
        continue;
      }
      size_t url_length = strlen(url);
      if (url_length && url[url_length - 1] == '/')
        url[url_length - 1] = 0;
      if (nvs_set_text("platform_url", url) == ESP_OK) {
        printf("platform url saved\n");
      }
      continue;
    }
    if (strcmp(line, "cabegin") == 0) {
      ca_base64_length = 0;
      ca_pem[0] = '\0';
      printf("certificate transfer started\n");
      continue;
    }
    if (strncmp(line, "cachunk ", 8) == 0) {
      const char *chunk = line + 8;
      size_t length = strlen(chunk);
      bool valid = length > 0;
      for (size_t i = 0; i < length; ++i) {
        if (!(isalnum((unsigned char)chunk[i]) || chunk[i] == '+' || chunk[i] == '/' ||
              chunk[i] == '='))
          valid = false;
      }
      if (!valid || ca_base64_length + length > MAX_CA_PEM - 128) {
        printf("certificate chunk rejected\n");
      } else {
        memcpy(ca_pem + ca_base64_length, chunk, length);
        ca_base64_length += length;
        ca_pem[ca_base64_length] = '\0';
        printf("certificate chunk saved\n");
      }
      continue;
    }
    if (strcmp(line, "caend") == 0) {
      if (ca_base64_length < 100 || ca_base64_length > MAX_CA_PEM - 128) {
        printf("certificate transfer invalid\n");
        continue;
      }
      memmove(ca_pem + 28, ca_pem, ca_base64_length);
      memcpy(ca_pem, "-----BEGIN CERTIFICATE-----\n", 28);
      size_t end = ca_base64_length + 28;
      memcpy(ca_pem + end, "\n-----END CERTIFICATE-----\n", 27);
      ca_pem[end + 27] = '\0';
      if (nvs_set_text("tls_ca", ca_pem) == ESP_OK)
        printf("platform certificate saved\n");
      continue;
    }
    if (strncmp(line, "settime ", 8) == 0) {
      char *end = NULL;
      long long epoch = strtoll(line + 8, &end, 10);
      if (!end || *end != '\0' || epoch < 1760000000LL || epoch >= 4102444800LL) {
        printf("invalid UTC epoch\n");
        continue;
      }
      if (!sync_clock((time_t)epoch) || nvs_set_text("utc_epoch", line + 8) != ESP_OK) {
        printf("UTC time could not be saved\n");
      } else {
        atomic_store(&clock_trusted, true);
        printf("UTC time saved\n");
      }
      continue;
    }
    if (strncmp(line, "pair ", 5) == 0) {
      claim_pairing(line + 5);
      continue;
    }

    printf("unknown command\n");
  }
}

void app_main(void) {
  bioems_update_init();
#ifdef CONFIG_BIOEMS_REQUIRE_PRODUCTION_SECURITY
  if (!bioems_security_policy_satisfied(true, esp_secure_boot_enabled(),
                                        esp_flash_encryption_enabled())) {
    ESP_LOGE(TAG, "PRODUCTION_SECURITY_REQUIRED: secure boot and flash encryption are not both "
                  "enabled; startup refused");
    return;
  }
#endif
  esp_err_t nvs_result = nvs_flash_init();
  if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
#ifdef CONFIG_BIOEMS_USB_AB_MAINTENANCE
    ESP_LOGE(TAG, "NVS initialization failed; preserving configuration and rebooting for rollback");
    esp_restart();
#else
    ESP_ERROR_CHECK(nvs_flash_erase());
#endif
    ESP_ERROR_CHECK(nvs_flash_init());
  } else {
    ESP_ERROR_CHECK(nvs_result);
  }

  // Bench bootstrap: restore the last trusted USB-provisioned epoch before TLS.
  // A restored old epoch is sufficient only for TLS bootstrap, never historical timestamps.
  char saved_epoch[24] = {0};
  if (nvs_get_text("utc_epoch", saved_epoch, sizeof(saved_epoch))) {
    time_t epoch = (time_t)strtoll(saved_epoch, NULL, 10);
    struct timeval utc = {.tv_sec = epoch, .tv_usec = 0};
    settimeofday(&utc, NULL);
  }

  clock_mutex = xSemaphoreCreateMutex();
  acquisition_mutex = xSemaphoreCreateMutex();
  if (!acquisition_mutex)
    ESP_LOGE(TAG, "ACQUISITION_MUTEX_UNAVAILABLE: operating task disabled");
  rtc_ready = bioems_rtc_init();
  char rtc_valid[4] = {0};
  time_t rtc_epoch = 0;
  if (rtc_ready && nvs_get_text("rtc_valid", rtc_valid, sizeof(rtc_valid)) &&
      strcmp(rtc_valid, "1") == 0 && bioems_rtc_read(&rtc_epoch)) {
    struct timeval utc = {.tv_sec = rtc_epoch, .tv_usec = 0};
    if (settimeofday(&utc, NULL) == 0) {
      atomic_store(&clock_trusted, true);
      ESP_LOGI(TAG, "UTC restored from commissioned DS3231 (battery/OSF valid)");
    }
  }
  if (!atomic_load(&clock_trusted))
    ESP_LOGW(TAG, "RTC_UNTRUSTED: fresh provisioning or authenticated server time required");

  ESP_ERROR_CHECK(esp_netif_init());
  runtime_policy_init();
  if (!bioems_ble_init())
    ESP_LOGE(TAG, "BLE_INIT_FAILED");
  bioems_ble_enable(runtime_policy.bluetooth);
  storage_ready = bioems_sd_mount();
  atomic_store(&queued_records, offline_queue_count());
  char initial_site_uuid[40] = {0}, initial_device_id[100] = {0};
  bool gsm_ready = bioems_gsm_init();
  if (!gsm_ready) ESP_LOGW(TAG, "GSM_MODEM_NOT_INITIALIZED");
  else (void)bioems_gsm_diagnostics(); // Read SIM identity and network state at every boot.
  direct_bus_ready = direct_pins_available() && bioems_direct_init();
  if (!direct_bus_ready) ESP_LOGE(TAG, "DIRECT_DS18B20_PIN_CONFLICT_OR_INIT_FAILED");
  direct_binding_state_t state = direct_binding_state();
  if (state == DIRECT_BINDING_INVALID)
    ESP_LOGE(TAG, "DIRECT_BINDING_INVALID: stored data retained; telemetry suspended until explicitly recommissioned");
  bool bound_direct = direct_bus_ready && acquisition_mutex && state == DIRECT_BOUND;
  char boot_binding[40];
  bool matched_sd = bound_direct && nvs_get_text("binding_id", boot_binding, sizeof(boot_binding)) &&
                    sd_queue_allows_binding(boot_binding);
  if (bound_direct && (!matched_sd || !gsm_ready || !bioems_sms_worker_init()))
    ESP_LOGW(TAG, "SMS_FAILOVER_WORKER_NOT_READY: verify SD journal, SIM800L UART and modem build setting");
  if (matched_sd && nvs_get_text("site_uuid", initial_site_uuid, sizeof(initial_site_uuid)) &&
      nvs_get_text("device_id", initial_device_id, sizeof(initial_device_id))) {
    bioems_alarm_config_init(initial_site_uuid, initial_device_id);
    local_alarm_engine_ready = bioems_alarm_config_ready() &&
      bioems_alarm_engine_init(bioems_alarm_config_bundle());
    if (bioems_alarm_config_ready() && !local_alarm_engine_ready)
      ESP_LOGE(TAG, "OFFLINE_ALARM_STATE_NOT_PERSISTED: SMS failover disabled");
  }
  if (!storage_ready)
    ESP_LOGW(TAG, "STORAGE_UNAVAILABLE: live delivery only");
  ESP_LOGI(TAG, "BIO-EMS Site Controller boot");
  print_status();
  if (bound_direct)
    connect_network();
  if (acquisition_mutex)
    xTaskCreate(sensor_poll_task, "sensor_poll", 32768, NULL, 5, NULL);
  command_loop();
}
