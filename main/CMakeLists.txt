idf_component_register(
# 哪些源文件需要参与编译
SRCS
    "main.cpp"
    "modules/services/services.cpp"
    "modules/display/display.cpp"
    "modules/hardware/hardware.cpp"
    "modules/file_system/file_system.cpp"
    "modules/audio/audio.cpp"
    "modules/system/system.cpp"
    "modules/system_monitor/system_monitor.cpp"
    "apps/pomodoro/pomodoro_app.cpp"
    "apps/alarm/alarm_app.cpp"
    "apps/timer/timer_app.cpp"
    "apps/game_2048/game_2048_app.cpp"
    "apps/wooden_fish/wooden_fish_app.cpp"
    "apps/settings/settings_app.cpp"
    "ui/ui.cpp"
    "ui/assets/fonts/ui_zh_20.c"
    "ui/assets/fonts/clock_digits_48.c"
    "platform/audio/audio_output.cpp"
    "platform/button/button_input.cpp"
    "platform/button/db_button_logic.cpp"
    "platform/display/display_service.cpp"
    "platform/imu/imu_input.cpp"
    "platform/power/power_service.cpp"
    "platform/rtc/clock_service.cpp"
  # 编译时去哪些目录寻找头文件
  INCLUDE_DIRS "."
  # 依赖哪些 ESP-IDF 组件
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
