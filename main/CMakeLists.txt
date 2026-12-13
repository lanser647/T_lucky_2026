idf_component_register(
  SRCS
    "main.cpp"
    "modules/services/services.cpp"
    "modules/display/display.cpp"
    "modules/hardware/hardware.cpp"
    "modules/file_system/file_system.cpp"
    "modules/audio/audio.cpp"
    "modules/system/system.cpp"
    "modules/system_monitor/system_monitor.cpp"
    "ui/ui.cpp"
    "platform/audio/audio_output.cpp"
    "platform/button/button_input.cpp"
    "platform/button/db_button_logic.cpp"
    "platform/display/display_service.cpp"
    "platform/imu/imu_input.cpp"
    "platform/power/power_service.cpp"
    "platform/rtc/clock_service.cpp"
  INCLUDE_DIRS "."
  REQUIRES
    esp_driver_gpio
    esp_driver_i2c
    esp_driver_spi
    esp_lcd
    esp_timer
    esp_system
    heap
    esp_hw_support
    freertos
    waveshare__esp32_s3_touch_amoled_2_16
    waveshare__qmi8658
    espressif__esp_lvgl_adapter
    espressif__esp_codec_dev
    espressif__esp_lcd_co5300
    lvgl__lvgl
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
idf_component_get_property(LVGL_LIB lvgl__lvgl COMPONENT_LIB)
target_compile_options(${LVGL_LIB} PRIVATE -Wno-attributes)
