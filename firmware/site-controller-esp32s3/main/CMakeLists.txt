idf_component_register(
  SRCS "main.c" "direct_ds18b20.c" "direct_ds18b20_codec.c" "tls_policy.c" "usb_update.c" "ethernet.c" "offline_queue.c" "sd_storage.c"
    "ble_relay.c" "relay_crypto.c" "runtime_policy.c" "rtc.c" "rtc_codec.c" "gsm.c" "gsm_protocol.c" "offline_alarm_config.c" "sms_journal.c" "sms_worker.c" "offline_alarm_engine.c"
  INCLUDE_DIRS "."
  REQUIRES bt app_update mbedtls bootloader_support nvs_flash esp_eth esp_wifi esp_event esp_netif esp_http_client json driver fatfs sdmmc esp_driver_sdspi esp_driver_i2c esp_timer
)

if(BIOEMS_NETWORK_BENCH)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE BIOEMS_NETWORK_BENCH=1)
endif()
