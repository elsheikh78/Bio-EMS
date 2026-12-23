#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define CONFIG_BIOEMS_SD_ENABLED 1
#define CONFIG_BIOEMS_SD_MOSI 4
#define CONFIG_BIOEMS_SD_MISO 5
#define CONFIG_BIOEMS_SD_SCLK 6
#define CONFIG_BIOEMS_SD_CS 7
#define CONFIG_BIOEMS_SD_QUEUE_RECORDS 20000
#define SPI3_HOST 3
#define SPI_DMA_CH_AUTO 0
#define GPIO_MODE_OUTPUT 1
#define GPIO_MODE_INPUT 2
#define GPIO_PULLUP_DISABLE 0
#define GPIO_PULLUP_ENABLE 1
#define GPIO_PULLDOWN_DISABLE 0
#define GPIO_INTR_DISABLE 0
#define ESP_OK 0
#define pdMS_TO_TICKS(x) (x)
typedef int esp_err_t;
typedef struct {uint64_t pin_bit_mask;int mode,pull_up_en,pull_down_en,intr_type;} gpio_config_t;
typedef struct {int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz;} spi_bus_config_t;
typedef struct {int slot,max_freq_khz;} sdmmc_host_t;
typedef struct {int host_id,gpio_cs;} sdspi_device_config_t;
typedef struct {bool format_if_mount_failed;int max_files,allocation_unit_size;} esp_vfs_fat_mount_config_t;
typedef struct {int x;} sdmmc_card_t;
#define SDSPI_HOST_DEFAULT() ((sdmmc_host_t){.max_freq_khz=20000})
#define SDSPI_DEVICE_CONFIG_DEFAULT() ((sdspi_device_config_t){0})
#define ESP_LOGI log_mock
#define ESP_LOGW log_mock
#define ESP_LOGE log_mock
void log_mock(const char*,const char*,...);
const char *esp_err_to_name(int);
int gpio_set_level(int,int); int gpio_get_level(int);int gpio_config(const gpio_config_t*);int gpio_reset_pin(int);
void esp_rom_delay_us(unsigned);void vTaskDelay(unsigned);
int spi_bus_initialize(int,const spi_bus_config_t*,int);int spi_bus_free(int);
int esp_vfs_fat_sdspi_mount(const char*,const sdmmc_host_t*,const sdspi_device_config_t*,const esp_vfs_fat_mount_config_t*,sdmmc_card_t**);
int esp_vfs_fat_sdcard_unmount(const char*,sdmmc_card_t*);
int sdmmc_get_status(sdmmc_card_t*);int esp_vfs_fat_info(const char*,uint64_t*,uint64_t*);
