idf_component_register(
# 哪些源文件需要参与编译
SRCS
    "main.cpp"
    "modules/log/log.cpp"
    "modules/services/services.cpp"
    "modules/storage/storage_nvs.cpp"
    "modules/display/display.cpp"
    "modules/hardware/hardware.cpp"
    "modules/button/button_service.cpp"
    "modules/power/power_manager.cpp"
    "modules/display/screen_manager.cpp"
    "ui/system_controls.cpp"
    "ui/pages/clock_page.cpp"
    "ui/pages/shore_clock_page.cpp"
    "ui/pages/about_page.cpp"
    "modules/file_system/file_system.cpp"
    "modules/audio/audio.cpp"
    "modules/audio/sound_effects.cpp"
    "modules/audio/sound_service.cpp"
    "modules/system/system.cpp"
    "modules/alarm/alarm_scheduler.cpp"
    "modules/alarm/alarm_service.cpp"
    "modules/time/time_service.cpp"
    "modules/wifi/wifi_service.cpp"
    "modules/http/http_server.cpp"
    "modules/time_sync/captive_dns.cpp"
    "modules/time_sync/time_sync_service.cpp"
    "modules/system_monitor/system_monitor.cpp"
    "apps/pomodoro/pomodoro_app.cpp"
    "apps/pomodoro/pomodoro_timer.cpp"
    "apps/alarm/alarm_app.cpp"
    "apps/timer/timer_app.cpp"
    "apps/timer/stopwatch.cpp"
    "apps/timer/countdown_timer.cpp"
    "apps/game_2048/game_2048_engine.cpp"
    "apps/game_2048/game_2048_app.cpp"
    "apps/wooden_fish/wooden_fish_app.cpp"
    "apps/wooden_fish/mallet_motion.cpp"
    "apps/settings/settings_app.cpp"
    "ui/ui.cpp"
    "ui/page_widgets.cpp"
    "ui/reminder_view.cpp"
    "ui/toast.cpp"
    "ui/pages/boot_page.cpp"
    "ui/pages/blessing_page.cpp"
    "ui/pages/game_2048_page.cpp"
    "ui/pages/timer_page.cpp"
    "ui/pages/alarm_page.cpp"
    "ui/pages/alarm_edit_page.cpp"
    "ui/pages/settings_page.cpp"
    "ui/pages/pomodoro_page.cpp"
    "ui/pages/wooden_fish_page.cpp"
    "ui/pages/time_sync_page.cpp"
    "ui/assets/images/woodfish_art.c"
    "ui/assets/images/huang_wallpaper.c"
    "ui/assets/images/app_icons.c"
    "ui/assets/images/bay_names.c"
    "ui/assets/fonts/ui_zh_20.c"
    "ui/assets/fonts/ui_zh_28.c"
    "ui/assets/fonts/clock_digits_36.c"
    "ui/assets/fonts/clock_digits_48.c"
    "ui/assets/fonts/clock_digits_76.c"
    "platform/audio/audio_output.cpp"
    "platform/button/button_input.cpp"
    "platform/button/db_button_logic.cpp"
    "platform/display/display_service.cpp"
    "platform/imu/imu_input.cpp"
    "platform/power/power_service.cpp"
    "platform/rtc/clock_service.cpp"
  # 编译时去哪些目录寻找头文件
  INCLUDE_DIRS "."
  EMBED_TXTFILES "modules/time_sync/web/time_sync.html"
  EMBED_FILES
    "modules/audio/assets/alarm_energetic.pcm"
    "modules/audio/assets/alarm_gentle.pcm"
  # 依赖哪些 ESP-IDF 组件
  REQUIRES
    esp_driver_gpio
    esp_driver_i2c
    esp_driver_i2s
    esp_driver_spi
    esp_lcd
    esp_timer
    esp_system
    spi_flash
    esp_psram
    nvs_flash
    log
    esp_wifi
    esp_netif
    esp_event
    esp_http_server
    lwip
    heap
    esp_hw_support
    freertos
    waveshare__esp32_s3_touch_amoled_2_16
    waveshare__qmi8658
    espressif__esp_lvgl_adapter
    espressif__esp_codec_dev
    espressif__esp_lcd_co5300
    lvgl__lvgl
    shore_ui
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)
idf_component_get_property(LVGL_LIB lvgl__lvgl COMPONENT_LIB)
target_compile_options(${LVGL_LIB} PRIVATE -Wno-attributes)

# 仅这四个源文件保留 DEBUG 代码，实际输出由 log_init() 按标签控制。
set_source_files_properties(
    "modules/wifi/wifi_service.cpp"
    "modules/http/http_server.cpp"
    "modules/time_sync/captive_dns.cpp"
    "modules/time_sync/time_sync_service.cpp"
    PROPERTIES COMPILE_DEFINITIONS "LOG_LOCAL_LEVEL=ESP_LOG_DEBUG"
)
