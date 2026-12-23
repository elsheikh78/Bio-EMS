#include "stub.h"
#include "sd_storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int init_count,free_count,mount_count,unmount_count,fail_mounts,open_count,delay_count,bus_busy;
static sdmmc_card_t card;
void log_mock(const char*a,const char*b,...){(void)a;(void)b;}
const char *esp_err_to_name(int e){(void)e; return "ERR";}
int gpio_set_level(int a,int b){(void)a;(void)b;return 0;}
int gpio_get_level(int a){(void)a;return 1;}
int gpio_config(const gpio_config_t*a){(void)a;return 0;}
int gpio_reset_pin(int a){(void)a;return 0;}
void esp_rom_delay_us(unsigned a){(void)a;}
void vTaskDelay(unsigned a){if(a==1500)++delay_count;}
int spi_bus_initialize(int h,const spi_bus_config_t*b,int dma){assert(!bus_busy && h==SPI3_HOST && b->mosi_io_num==4 && b->miso_io_num==5 && b->sclk_io_num==6 && dma==0);++init_count;bus_busy=1;return 0;}
int spi_bus_free(int h){assert(h==SPI3_HOST && bus_busy);++free_count;bus_busy=0;return 0;}
int esp_vfs_fat_sdspi_mount(const char*p,const sdmmc_host_t*h,const sdspi_device_config_t*s,const esp_vfs_fat_mount_config_t*m,sdmmc_card_t**c){
  assert(bus_busy && !strcmp(p,"/sdcard") && h->slot==SPI3_HOST && h->max_freq_khz==400 && s->host_id==SPI3_HOST && s->gpio_cs==7 && !m->format_if_mount_failed);
  ++mount_count;if(fail_mounts){--fail_mounts;return 0x109;}*c=&card;return 0;
}
int esp_vfs_fat_sdcard_unmount(const char*p,sdmmc_card_t*c){assert(!strcmp(p,"/sdcard")&&c==&card);++unmount_count;return 0;}
int sdmmc_get_status(sdmmc_card_t*c){assert(c==&card);return 0;}
int esp_vfs_fat_info(const char*p,uint64_t*t,uint64_t*f){assert(!strcmp(p,"/sdcard"));*t=100;*f=80;return 0;}
bool offline_queue_open(const char*p,unsigned n){assert(!strcmp(p,"/sdcard/bioqueue")&&n==20000);++open_count;return true;}
int offline_queue_peek(char*r,size_t n){(void)r;assert(n==768);return 0;}
int main(void){
  fail_mounts=1;assert(bioems_sd_mount() && bioems_sd_is_mounted());assert(mount_count==2&&init_count==2&&free_count==1&&open_count==1&&delay_count==1);
  unsigned usage=0;assert(bioems_sd_usage(&usage)&&usage==20);
  fail_mounts=2;assert(!bioems_sd_mount()&&!bioems_sd_is_mounted());assert(mount_count==4&&init_count==4&&free_count==4&&unmount_count==1&&open_count==1);
  assert(bioems_sd_mount()&&bioems_sd_is_mounted());assert(mount_count==5&&open_count==2);
  puts("SD bench: 400 kHz, bounded retry, no format, SPI3 pins, cleanup, queue initialization PASS");
}
