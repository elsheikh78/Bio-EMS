#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BIOEMS_DIRECT_PROFILE "direct-ds18b20"
#define BIOEMS_RS485_PROFILE "rs485-sim-d4"
#define BIOEMS_DIRECT_BUS_COUNT 8
#define BIOEMS_DIRECT_CHANNELS 16
#define BIOEMS_DIRECT_MAP_LEN (17 * BIOEMS_DIRECT_CHANNELS)

enum { DIRECT_OK, DIRECT_MISSING, DIRECT_CRC, DIRECT_BUS_FAULT };
typedef struct {
  uint8_t bus;
  uint8_t rom[8];
  uint8_t status;
  double value;
} bioems_direct_probe_t;

extern const int bioems_direct_bus_pins[BIOEMS_DIRECT_BUS_COUNT];
uint8_t bioems_direct_crc8(const uint8_t *data, size_t size);
bool bioems_direct_rom_parse(const char *text, uint8_t rom[8]);
void bioems_direct_rom_format(const uint8_t rom[8], char text[17]);
bool bioems_direct_map_parse(const char *map, bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS]);
bool bioems_direct_init(void);
bool bioems_direct_read(bioems_direct_probe_t *probes, size_t count);
bool bioems_direct_discover(bioems_direct_probe_t *probes, size_t *count, bool *truncated,
                            uint8_t bus_status[BIOEMS_DIRECT_BUS_COUNT]);
