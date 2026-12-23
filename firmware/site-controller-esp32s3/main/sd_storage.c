#include "sd_storage.h"
#include "driver/sdspi_host.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdint.h>
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "offline_queue.h"
#include "sdmmc_cmd.h"

static sdmmc_card_t *active_card;
static bool bus_started;
#if CONFIG_BIOEMS_SD_ENABLED
static const char *SD_TAG = "bioems_sd_bench";
#define BIOEMS_SD_BENCH_FREQ_KHZ 400
// Bench-only preconditioning: reproduce the two slow raw CMD0/CMD8 probes
// preceding successful 400 kHz initialization in the recorded 23 Dec test.
// Commands only reset/probe volatile card state; no data sectors are written.
static uint8_t sd_bench_xfer(uint8_t value, unsigned half_us) {
  uint8_t rx = 0;
  for (int b = 7; b >= 0; --b) {
    gpio_set_level(CONFIG_BIOEMS_SD_MOSI, (value >> b) & 1);
    esp_rom_delay_us(half_us);
    gpio_set_level(CONFIG_BIOEMS_SD_SCLK, 1);
    esp_rom_delay_us(half_us);
    rx = (uint8_t)((rx << 1) | gpio_get_level(CONFIG_BIOEMS_SD_MISO));
    gpio_set_level(CONFIG_BIOEMS_SD_SCLK, 0);
  }
  return rx;
}
static uint8_t sd_bench_cmd(unsigned n, uint32_t arg, uint8_t crc,
                            unsigned half_us, uint8_t *extra, unsigned count) {
  gpio_set_level(CONFIG_BIOEMS_SD_CS, 0);
  (void)sd_bench_xfer(0xff, half_us);
  const uint8_t frame[] = {0x40 | n, arg >> 24, arg >> 16, arg >> 8, arg, crc};
  for (unsigned i = 0; i < sizeof(frame); ++i) (void)sd_bench_xfer(frame[i], half_us);
  uint8_t r = 0xff;
  for (int i = 0; i < 16; ++i) {
    r = sd_bench_xfer(0xff, half_us);
    if (!(r & 0x80)) break;
  }
  if (!(r & 0x80) && !(r & 0x04))
    for (unsigned i = 0; i < count; ++i) extra[i] = sd_bench_xfer(0xff, half_us);
  gpio_set_level(CONFIG_BIOEMS_SD_CS, 1);
  (void)sd_bench_xfer(0xff, half_us);
  return r;
}
static void sd_bench_precondition(void) {
  const gpio_config_t out = {
      .pin_bit_mask = (1ULL << CONFIG_BIOEMS_SD_MOSI) | (1ULL << CONFIG_BIOEMS_SD_SCLK) | (1ULL << CONFIG_BIOEMS_SD_CS),
      .mode = GPIO_MODE_OUTPUT, .pull_up_en = GPIO_PULLUP_DISABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE};
  const gpio_config_t in = {.pin_bit_mask = 1ULL << CONFIG_BIOEMS_SD_MISO,
      .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE};
  gpio_set_level(CONFIG_BIOEMS_SD_CS, 1);
  gpio_set_level(CONFIG_BIOEMS_SD_MOSI, 1);
  gpio_set_level(CONFIG_BIOEMS_SD_SCLK, 0);
  if (gpio_config(&out) != ESP_OK || gpio_config(&in) != ESP_OK) {
    ESP_LOGW(SD_TAG, "SD precondition GPIO configuration failed");
    goto reset;
  }
  gpio_set_level(CONFIG_BIOEMS_SD_CS, 1);
  gpio_set_level(CONFIG_BIOEMS_SD_MOSI, 1);
  gpio_set_level(CONFIG_BIOEMS_SD_SCLK, 0);
  const unsigned timing[] = {20, 5};
  for (unsigned i = 0; i < sizeof(timing) / sizeof(timing[0]); ++i) {
    const unsigned d = timing[i];
    for (unsigned j = 0; j < 12; ++j) (void)sd_bench_xfer(0xff, d);
    uint8_t r0 = 0xff, extra[4] = {0};
    for (unsigned j = 0; j < 3; ++j) {
      r0 = sd_bench_cmd(0, 0, 0x95, d, NULL, 0);
      if (r0 == 1) break;
      vTaskDelay(pdMS_TO_TICKS(30));
    }
    uint8_t r8 = r0 == 1 ? sd_bench_cmd(8, 0x1aa, 0x87, d, extra, 4) : 0xff;
    ESP_LOGI(SD_TAG, "SD precondition half-us=%u CMD0=%02x CMD8=%02x echo=%02x%02x", d, r0, r8, extra[2], extra[3]);
  }
reset:
  gpio_reset_pin(CONFIG_BIOEMS_SD_MOSI);
  gpio_reset_pin(CONFIG_BIOEMS_SD_MISO);
  gpio_reset_pin(CONFIG_BIOEMS_SD_SCLK);
  gpio_reset_pin(CONFIG_BIOEMS_SD_CS);
}
#endif
bool bioems_sd_mount(void) {
  if (active_card) {
    if (esp_vfs_fat_sdcard_unmount("/sdcard", active_card) != ESP_OK) return false;
    active_card = NULL;
  }
  if (bus_started) {
    if (spi_bus_free(SPI3_HOST) != ESP_OK) return false;
    bus_started = false;
  }
#if CONFIG_BIOEMS_SD_ENABLED
  // This separate bench candidate retains the operating protocol and all
  // non-SD components. Give the separate card supply time to stabilize.
  ESP_LOGI(SD_TAG, "SD_BENCH_PATCH=pilot.15-sdbench.1 max_freq_khz=%d", BIOEMS_SD_BENCH_FREQ_KHZ);
  vTaskDelay(pdMS_TO_TICKS(1500));
  // Separate SPI3 bus: W5500 owns SPI2. Do not share its CS or initialize its bus twice.
  spi_bus_config_t bus = {.mosi_io_num = CONFIG_BIOEMS_SD_MOSI,
                          .miso_io_num = CONFIG_BIOEMS_SD_MISO,
                          .sclk_io_num = CONFIG_BIOEMS_SD_SCLK,
                          .quadwp_io_num = -1,
                          .quadhd_io_num = -1,
                          .max_transfer_sz = 4096};
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI3_HOST;
  host.max_freq_khz = BIOEMS_SD_BENCH_FREQ_KHZ;
  sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot.host_id = SPI3_HOST;
  slot.gpio_cs = CONFIG_BIOEMS_SD_CS;
  esp_vfs_fat_mount_config_t mount = {
      .format_if_mount_failed = false, .max_files = 4, .allocation_unit_size = 16 * 1024};
  sdmmc_card_t *card = NULL;
  // Only retry failed card/FAT initialization, never format or discard data.
  for (unsigned attempt = 1; attempt <= 2; ++attempt) {
    sd_bench_precondition();
    esp_err_t err = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
      ESP_LOGE(SD_TAG, "SD SPI3 init failed: %s", esp_err_to_name(err));
      return false;
    }
    bus_started = true;
    err = esp_vfs_fat_sdspi_mount("/sdcard", &host, &slot, &mount, &card);
    ESP_LOGI(SD_TAG, "SD mount attempt=%u result=%s (0x%x)", attempt, esp_err_to_name(err), (unsigned)err);
    if (err == ESP_OK) break;
    card = NULL;
    err = spi_bus_free(SPI3_HOST);
    if (err != ESP_OK) {
      ESP_LOGE(SD_TAG, "SD SPI3 release failed: %s", esp_err_to_name(err));
      return false;
    }
    bus_started = false;
    if (attempt < 2) vTaskDelay(pdMS_TO_TICKS(250));
  }
  if (!card) return false;
  active_card = card;
  if (!offline_queue_open("/sdcard/bioqueue", CONFIG_BIOEMS_SD_QUEUE_RECORDS))
    return false;
  char record[OFFLINE_RECORD_MAX];
  return offline_queue_peek(record, sizeof(record)) >= 0;
#else
  return false;
#endif
}

bool bioems_sd_is_mounted(void) { return active_card != NULL; }

bool bioems_sd_usage(unsigned *percent) {
  uint64_t total = 0, free_bytes = 0;
  if (!active_card || sdmmc_get_status(active_card) != ESP_OK ||
      esp_vfs_fat_info("/sdcard", &total, &free_bytes) != ESP_OK || !total)
    return false;
  *percent = (unsigned)((total - free_bytes) * 100 / total);
  return true;
}
