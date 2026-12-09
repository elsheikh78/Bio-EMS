#include "direct_ds18b20.h"
#include <string.h>

uint8_t bioems_direct_crc8(const uint8_t *data, size_t size) {
  uint8_t crc = 0;
  while (size--) {
    crc ^= *data++;
    for (unsigned i = 0; i < 8; ++i)
      crc = (crc >> 1) ^ ((crc & 1) ? 0x8c : 0);
  }
  return crc;
}

static int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool bioems_direct_rom_parse(const char *text, uint8_t rom[8]) {
  if (!text || strlen(text) != 16) return false;
  for (unsigned i = 0; i < 8; ++i) {
    int hi = hex_digit(text[2*i]), lo = hex_digit(text[2*i+1]);
    if (hi < 0 || lo < 0) return false;
    rom[i] = (hi << 4) | lo;
  }
  return rom[0] == 0x28 && bioems_direct_crc8(rom, 8) == 0;
}

void bioems_direct_rom_format(const uint8_t rom[8], char text[17]) {
  static const char hex[] = "0123456789ABCDEF";
  for (unsigned i = 0; i < 8; ++i) {
    text[2*i] = hex[rom[i] >> 4];
    text[2*i+1] = hex[rom[i] & 15];
  }
  text[16] = '\0';
}

bool bioems_direct_map_parse(const char *map, bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS]) {
  if (!map || strlen(map) != BIOEMS_DIRECT_MAP_LEN) return false;
  memset(probes, 0, BIOEMS_DIRECT_CHANNELS * sizeof(*probes));
  bool any = false;
  for (unsigned i = 0; i < BIOEMS_DIRECT_CHANNELS; ++i) {
    const char *slot = map + (17*i);
    if (slot[0] == '-') continue;
    char rom[17] = {0};
    memcpy(rom, slot + 1, 16);
    if (slot[0] < '1' || slot[0] > '0' + BIOEMS_DIRECT_BUS_COUNT ||
        !bioems_direct_rom_parse(rom, probes[i].rom)) return false;
    probes[i].bus = slot[0] - '0';
    for (unsigned j = 0; j < i; ++j)
      if (probes[j].bus && memcmp(probes[j].rom, probes[i].rom, 8) == 0) return false;
    any = true;
  }
  return any;
}

