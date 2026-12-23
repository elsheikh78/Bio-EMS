#include "direct_ds18b20.h"
#include <string.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

// 39–42 are only available when the external GPIO JTAG pin group is unused.
const int bioems_direct_bus_pins[BIOEMS_DIRECT_BUS_COUNT] = {1, 2, 15, 16, 39, 40, 41, 42};
static SemaphoreHandle_t bus_mutex;
static portMUX_TYPE timing_lock = portMUX_INITIALIZER_UNLOCKED;
static bool initialized;

bool bioems_direct_init(void) {
  // Created once by app_main. GPIO configuration remains lazy: never touch Direct
  // pins on an operational legacy device just because the driver is compiled in.
  bus_mutex = xSemaphoreCreateMutex();
  return bus_mutex != NULL;
}

static bool take_bus(void) {
  if (!bus_mutex || xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(2500)) != pdTRUE) return false;
  if (!initialized) {
    gpio_config_t cfg = {.mode = GPIO_MODE_INPUT_OUTPUT_OD, .pull_up_en = GPIO_PULLUP_DISABLE,
                         .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE};
    for (unsigned i = 0; i < BIOEMS_DIRECT_BUS_COUNT; ++i) {
      gpio_num_t pin = bioems_direct_bus_pins[i];
      gpio_set_level(pin, 1);
      cfg.pin_bit_mask |= 1ULL << pin;
    }
    if (gpio_config(&cfg) != ESP_OK) {
      xSemaphoreGive(bus_mutex);
      return false;
    }
    initialized = true;
  }
  return true;
}

static int reset_bus(gpio_num_t pin) {
  if (!gpio_get_level(pin)) return DIRECT_BUS_FAULT;
  portENTER_CRITICAL(&timing_lock);
  gpio_set_level(pin, 0);
  esp_rom_delay_us(490);
  gpio_set_level(pin, 1);
  esp_rom_delay_us(70);
  bool present = !gpio_get_level(pin);
  portEXIT_CRITICAL(&timing_lock);
  esp_rom_delay_us(420);
  if (!gpio_get_level(pin)) return DIRECT_BUS_FAULT;
  return present ? DIRECT_OK : DIRECT_MISSING;
}

static void write_bit(gpio_num_t pin, unsigned value) {
  portENTER_CRITICAL(&timing_lock);
  gpio_set_level(pin, 0);
  esp_rom_delay_us(value ? 5 : 62);
  gpio_set_level(pin, 1);
  portEXIT_CRITICAL(&timing_lock);
  esp_rom_delay_us(value ? 64 : 7);
}

static unsigned read_bit(gpio_num_t pin) {
  portENTER_CRITICAL(&timing_lock);
  gpio_set_level(pin, 0);
  esp_rom_delay_us(3);
  gpio_set_level(pin, 1);
  esp_rom_delay_us(8);
  unsigned value = gpio_get_level(pin);
  portEXIT_CRITICAL(&timing_lock);
  esp_rom_delay_us(57);
  return value;
}

static void write_byte(gpio_num_t pin, unsigned value) {
  for (unsigned bit = 0; bit < 8; ++bit) write_bit(pin, (value >> bit) & 1);
}

static uint8_t read_byte(gpio_num_t pin) {
  uint8_t byte = 0;
  for (unsigned bit = 0; bit < 8; ++bit) byte |= read_bit(pin) << bit;
  return byte;
}

static void collect_scratchpad(gpio_num_t pin, bioems_direct_probe_t *probe) {
  probe->status = reset_bus(pin);
  if (probe->status) return;
  write_byte(pin, 0x55); // MATCH ROM: a disconnected sensor cannot occupy another slot.
  for (unsigned i = 0; i < 8; ++i) write_byte(pin, probe->rom[i]);
  write_byte(pin, 0xbe);
  uint8_t data[9];
  for (unsigned i = 0; i < sizeof(data); ++i) data[i] = read_byte(pin);
  if (data[0] == 0xff && data[1] == 0xff && data[2] == 0xff && data[3] == 0xff &&
      data[4] == 0xff && data[5] == 0xff && data[6] == 0xff && data[7] == 0xff && data[8] == 0xff) {
    probe->status = DIRECT_MISSING;
    return;
  }
  if (bioems_direct_crc8(data, sizeof(data)) || (data[4] & 0x9f) != 0x1f) {
    probe->status = DIRECT_CRC;
    return;
  }
  uint16_t raw = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
  raw &= (uint16_t)(0xffffu << (3 - ((data[4] >> 5) & 3)));
  probe->value = (int16_t)raw / 16.0;
  if (probe->value < -55.0 || probe->value > 125.0) probe->status = DIRECT_CRC;
}

static void read_locked(bioems_direct_probe_t *probes, size_t count) {
  bool needed[BIOEMS_DIRECT_BUS_COUNT] = {0};
  int status[BIOEMS_DIRECT_BUS_COUNT] = {0};
  bool conversion = false;
  for (size_t i = 0; i < count; ++i)
    if (probes[i].bus && probes[i].bus <= BIOEMS_DIRECT_BUS_COUNT) needed[probes[i].bus - 1] = true;
  for (unsigned i = 0; i < BIOEMS_DIRECT_BUS_COUNT; ++i) {
    if (!needed[i]) continue;
    gpio_num_t pin = bioems_direct_bus_pins[i];
    status[i] = reset_bus(pin);
    if (status[i]) continue;
    write_byte(pin, 0xcc);
    write_byte(pin, 0xb4);  // READ POWER SUPPLY: any parasite-powered probe pulls low.
    if (!read_bit(pin)) {
      status[i] = DIRECT_BUS_FAULT;
      continue;
    }
    status[i] = reset_bus(pin);
    if (status[i]) continue;
    write_byte(pin, 0xcc);
    write_byte(pin, 0x44);  // Three-wire externally-powered probes only.
    conversion = true;
  }
  if (conversion) vTaskDelay(pdMS_TO_TICKS(800) + 1);
  for (unsigned i = 0; i < BIOEMS_DIRECT_BUS_COUNT; ++i)
    if (needed[i] && !status[i] && !read_bit(bioems_direct_bus_pins[i])) status[i] = DIRECT_BUS_FAULT;
  for (size_t i = 0; i < count; ++i) {
    unsigned bus = probes[i].bus;
    if (!bus || bus > BIOEMS_DIRECT_BUS_COUNT) continue;
    probes[i].status = status[bus - 1];
    if (probes[i].status == DIRECT_OK) collect_scratchpad(bioems_direct_bus_pins[bus - 1], &probes[i]);
  }
}

bool bioems_direct_read(bioems_direct_probe_t *probes, size_t count) {
  if (!take_bus()) return false;
  read_locked(probes, count);
  xSemaphoreGive(bus_mutex);
  return true;
}

static bool search_next(gpio_num_t pin, uint8_t rom[8], unsigned *discrepancy) {
  if (reset_bus(pin) != DIRECT_OK) return false;
  write_byte(pin, 0xf0);
  unsigned last_zero = 0;
  for (unsigned bit = 1; bit <= 64; ++bit) {
    unsigned id = read_bit(pin), inverse = read_bit(pin);
    if (id && inverse) return false;
    uint8_t mask = 1u << ((bit - 1) & 7);
    uint8_t *byte = rom + (bit - 1) / 8;
    unsigned choice = id;
    if (id == inverse) {
      choice = bit < *discrepancy ? ((*byte & mask) != 0) : bit == *discrepancy;
      if (!choice) last_zero = bit;
    }
    if (choice) *byte |= mask;
    else *byte &= (uint8_t)~mask;
    write_bit(pin, choice);
  }
  *discrepancy = last_zero;
  return true;
}

bool bioems_direct_discover(bioems_direct_probe_t *probes, size_t *count, bool *truncated,
                            uint8_t bus_status[BIOEMS_DIRECT_BUS_COUNT]) {
  *count = 0;
  *truncated = false;
  memset(bus_status, DIRECT_MISSING, BIOEMS_DIRECT_BUS_COUNT);
  if (!take_bus()) return false;
  for (unsigned i = 0; i < BIOEMS_DIRECT_BUS_COUNT; ++i) {
    uint8_t rom[8] = {0};
    unsigned discrepancy = 0, attempts = 0;
    bus_status[i] = reset_bus(bioems_direct_bus_pins[i]);
    if (bus_status[i] != DIRECT_OK) continue;
    do {
      if (!search_next(bioems_direct_bus_pins[i], rom, &discrepancy)) {
        bus_status[i] = DIRECT_BUS_FAULT;
        break;
      }
      if (bioems_direct_crc8(rom, 8) != 0) bus_status[i] = DIRECT_CRC;
      else if (rom[0] == 0x28) {
        if (*count == BIOEMS_DIRECT_CHANNELS) {
          *truncated = true;
          break;
        }
        bioems_direct_probe_t *probe = &probes[(*count)++];
        *probe = (bioems_direct_probe_t){.bus = i + 1};
        memcpy(probe->rom, rom, 8);
      }
      if (++attempts == 32 && discrepancy) {
        *truncated = true;
        break;
      }
      // Very noisy or unusually large buses must not monopolize the acquisition task.
      vTaskDelay(1);
    } while (discrepancy);
    if (*truncated) break;
  }
  read_locked(probes, *count);
  for (size_t i = 0; i < *count; ++i)
    if (probes[i].status >= DIRECT_CRC && bus_status[probes[i].bus - 1] < probes[i].status)
      bus_status[probes[i].bus - 1] = probes[i].status;
  xSemaphoreGive(bus_mutex);
  return true;
}
