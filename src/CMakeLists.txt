idf_component_register(
    SRCS
        "main.c"
        "board/board.c"
        "board/board_crowpanel5.c"
        "board/board_crowpanel7.c"
        "board/board_crowpanel_p4_5.c"
        "board/display.c"
        "board/sdcard.c"
        "net/settings.c"
        "net/wifi.c"
        "net/discovery.c"
        "net/fw_client.c"
        "net/ota.c"
        "app/jobs.c"
        "app/sd_catalog.c"
        "app/state.c"
        "render/thr_preview.c"
        # Both type scales: 18/21/26/36 for the 5B, 12/14/17/24 for the 7.
        # theme.h references one set per board and --gc-sections drops the
        # other, so listing both costs nothing in the image.
        "ui/fonts/outfit_18.c"
        "ui/fonts/outfit_21.c"
        "ui/fonts/outfit_sb_26.c"
        "ui/fonts/outfit_sb_36.c"
        "ui/fonts/outfit_12.c"
        "ui/fonts/outfit_14.c"
        "ui/fonts/outfit_sb_17.c"
        "ui/fonts/outfit_sb_24.c"
        "ui/screen_sleep.c"
        "ui/theme.c"
        "ui/ui.c"
        "ui/pages/page_browse.c"
        "ui/pages/page_playlists.c"
        "ui/pages/page_control.c"
        "ui/pages/page_light.c"
        "ui/pages/page_now_playing.c"
    INCLUDE_DIRS
        "."
    REQUIRES
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_http_client
        esp_http_server
        esp_https_ota
        esp-tls
        app_update
        esp_app_format
        json
        esp_timer
        fatfs
        sdmmc
        esp_driver_sdspi
        esp_driver_sdmmc
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_i2c
        esp_hw_support
)

# idf.py builds (no PlatformIO build_flags): the ESP32-P4 target IS the
# CrowPanel Advanced 5" P4 -- it is the only P4 board this tree supports.
# PlatformIO envs keep passing their own -DBOARD_* flags and are unaffected.
if(CONFIG_IDF_TARGET_ESP32P4)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        BOARD_CROWPANEL_P4_5
        BOARD_PANEL_800X480
        LV_LVGL_H_INCLUDE_SIMPLE)
    # wifi.c's strncpy into wifi_config_t is deliberate (a 32-char SSID has no
    # NUL); esp_wifi_remote's copy of that struct drops the nonstring
    # attribute the native one carries, so GCC flags it. Warn, don't fail.
    target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=stringop-truncation)
endif()
