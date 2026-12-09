#include "direct_ds18b20.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  char map[BIOEMS_DIRECT_MAP_LEN+1], hex[17];
  uint8_t a[8] = {0x28, 0x33, 0xa1, 0x42, 0x04, 0x11, 0xcb};
  a[7] = bioems_direct_crc8(a, 7);
  assert(bioems_direct_crc8(a, 8) == 0);
  bioems_direct_rom_format(a, hex);
  assert(strncmp(hex, "2833A1420411CB", 14) == 0);
  uint8_t parsed[8];
  assert(bioems_direct_rom_parse(hex, parsed) && memcmp(parsed, a, 8) == 0);
  char saved = hex[15];
  hex[15] = saved == '0' ? '1' : '0';
  assert(!bioems_direct_rom_parse(hex, parsed));
  hex[15] = saved;
  hex[4] = 'a';
  assert(!bioems_direct_rom_parse(hex, parsed));
  hex[4] = 'A';
  assert(!bioems_direct_rom_parse("28", parsed));

  memset(map, '-', BIOEMS_DIRECT_MAP_LEN);
  map[BIOEMS_DIRECT_MAP_LEN] = '\0';
  bioems_direct_probe_t probes[BIOEMS_DIRECT_CHANNELS];
  assert(!bioems_direct_map_parse(map, probes));
  map[17*15] = '8';
  memcpy(map + 17*15 + 1, hex, 16);
  assert(bioems_direct_map_parse(map, probes));
  for (unsigned i = 0; i < 15; ++i) assert(probes[i].bus == 0);
  assert(probes[15].bus == 8 && memcmp(probes[15].rom, a, 8) == 0);
  map[17*15] = '9';
  assert(!bioems_direct_map_parse(map, probes));
  map[17*15] = '8';
  map[0] = '2';
  memcpy(map + 1, hex, 16);
  assert(!bioems_direct_map_parse(map, probes));
  a[2] ^= 0xff;
  a[7] = bioems_direct_crc8(a, 7);
  bioems_direct_rom_format(a, hex);
  memcpy(map + 1, hex, 16);
  assert(bioems_direct_map_parse(map, probes) && probes[0].bus == 2 && probes[15].bus == 8);
  puts("Direct DS18B20 codec and stable channel map: PASS");
  return 0;
}
