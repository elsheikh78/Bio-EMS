/* Independent read-only card-protocol diagnostic. Never mounts FAT, writes
 * a sector, calls NVS, enables Wi-Fi, or accesses RTC. */
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#define MOSI GPIO_NUM_4
#define MISO GPIO_NUM_5
#define SCK GPIO_NUM_6
#define CS GPIO_NUM_7
static unsigned half_us = 20;
static void setup_gpio(void) {
    gpio_config_t out = {.pin_bit_mask=(1ULL<<MOSI)|(1ULL<<SCK)|(1ULL<<CS),.mode=GPIO_MODE_OUTPUT,.pull_up_en=GPIO_PULLUP_DISABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    gpio_config_t in = {.pin_bit_mask=1ULL<<MISO,.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    // Program output latches before enabling GPIO output.
    gpio_set_level(CS,1); gpio_set_level(MOSI,1); gpio_set_level(SCK,0);
    ESP_ERROR_CHECK(gpio_config(&out)); ESP_ERROR_CHECK(gpio_config(&in));
    gpio_set_level(CS,1); gpio_set_level(MOSI,1); gpio_set_level(SCK,0);
}
static uint8_t xfer(uint8_t v) {
    uint8_t rx=0;
    for(int b=7;b>=0;b--){
        gpio_set_level(MOSI,(v>>b)&1);
        esp_rom_delay_us(half_us);
        gpio_set_level(SCK,1);
        esp_rom_delay_us(half_us);
        rx=(uint8_t)((rx<<1)|gpio_get_level(MISO));
        gpio_set_level(SCK,0);
    }
    return rx;
}
static void deselect(void) {gpio_set_level(CS,1); (void)xfer(0xff);}
static void clocks(void) {gpio_set_level(CS,1);for(int i=0;i<12;i++) (void)xfer(0xff);}
static uint8_t cmd(unsigned n,uint32_t arg,uint8_t crc,uint8_t *extra,unsigned count) {
    gpio_set_level(CS,0); (void)xfer(0xff);
    const uint8_t frame[]={0x40|n,arg>>24,arg>>16,arg>>8,arg,crc};
    for(unsigned i=0;i<sizeof(frame);i++) (void)xfer(frame[i]);
    printf("CMD%u RX:",n);
    uint8_t r=0xff;
    for(int i=0;i<16;i++){r=xfer(0xff);printf(" %02X",r);if(!(r&0x80)) break;}
    printf(" | R1=%02X",r);
    if(!(r&0x80) && !(r&0x04)){
        for(unsigned i=0;i<count;i++){extra[i]=xfer(0xff);printf(" %02X",extra[i]);}
    }
    printf("\n");deselect();return r;
}
static void raw_probe(unsigned delay) {
    half_us=delay;
    printf("RAW_SPI half_period=%u us; CS=7 SCK=6 MOSI=4 MISO=5\n",delay);
    clocks(); printf("MISO idle (weak pull-up): %d\n",gpio_get_level(MISO));
    uint8_t r0=0xff, response[4]={0};
    for(int attempt=0;attempt<3;attempt++){r0=cmd(0,0,0x95,NULL,0);if(r0==1)break;vTaskDelay(pdMS_TO_TICKS(30));}
    if(r0!=1){puts("RAW_RESULT=CMD0_NO_VALID_IDLE");return;}
    uint8_t r8=cmd(8,0x1aa,0x87,response,4);
    if(r8==1 && response[2]==1 && response[3]==0xaa) puts("RAW_RESULT=CMD0_CMD8_OK");
    else if(r8==5) puts("RAW_RESULT=CMD8_ILLEGAL_LEGACY_CARD");
    else puts("RAW_RESULT=CMD8_INVALID");
}
static void idf_probe(unsigned max_freq_khz) {
    printf("IDF_SPI3_PROBE max_freq_khz=%u\n",max_freq_khz);
    gpio_reset_pin(MOSI);gpio_reset_pin(MISO);gpio_reset_pin(SCK);gpio_reset_pin(CS);
    spi_bus_config_t bus={.mosi_io_num=MOSI,.miso_io_num=MISO,.sclk_io_num=SCK,.quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=4096};
    esp_err_t e=spi_bus_initialize(SPI3_HOST,&bus,SPI_DMA_CH_AUTO);
    printf("IDF_SPI_BUS=%s (0x%X)\n",esp_err_to_name(e),e);
    if(e!=ESP_OK)return;
    sdmmc_host_t host=SDSPI_HOST_DEFAULT();
    host.slot=SPI3_HOST;
    // Baseline uses stock maximum; second pass caps frequency. No FAT mount or writes.
    host.max_freq_khz=max_freq_khz;
    sdspi_device_config_t dev=SDSPI_DEVICE_CONFIG_DEFAULT();
    dev.host_id=SPI3_HOST;dev.gpio_cs=CS;
    sdspi_dev_handle_t handle;
    e=host.init();
    printf("IDF_HOST=%s (0x%X)\n",esp_err_to_name(e),e);
    if(e==ESP_OK){
        e=sdspi_host_init_device(&dev,&handle);
        printf("IDF_DEVICE=%s (0x%X)\n",esp_err_to_name(e),e);
        if(e==ESP_OK){
            host.slot=handle;
            sdmmc_card_t card={0};
            e=sdmmc_card_init(&host,&card);
            printf("IDF_CARD_INIT=%s (0x%X)\n",esp_err_to_name(e),e);
            if(e==ESP_OK)printf("IDF_CARD_READY capacity_sectors=%lu sector_bytes=%u\n",(unsigned long)card.csd.capacity,(unsigned)card.csd.sector_size);
            esp_err_t cleanup=sdspi_host_remove_device(handle);
            if(cleanup!=ESP_OK)printf("IDF_DEVICE_RELEASE=%s\n",esp_err_to_name(cleanup));
        }
    }
    esp_err_t cleanup=spi_bus_free(SPI3_HOST);
    if(cleanup!=ESP_OK)printf("IDF_BUS_RELEASE=%s\n",esp_err_to_name(cleanup));
}
void app_main(void){
    // Time for separately powered adapter to stabilize. No NVS/RTC init.
    vTaskDelay(pdMS_TO_TICKS(1500));
    unsigned run=0;
    for(;;){
        printf("\nBIOEMS_SD_DIAG_BEGIN run=%u idf=%s\n",++run,esp_get_idf_version());
        idf_probe(SDMMC_FREQ_DEFAULT);
        setup_gpio();raw_probe(20);raw_probe(5);idf_probe(400);
        puts("BIOEMS_SD_DIAG_END");fflush(stdout);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
