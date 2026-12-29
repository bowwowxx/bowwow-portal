file(GLOB assets "assets/*.bin")
idf_component_register(
    SRCS "main.c" "portal_ui.c" "portal_idle.c" "portal_net.c" "portal_font_16.c" "portal_font_20.c" "waveshare_rgb_lcd_port.c"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi esp_event esp_netif esp_http_client json nvs_flash esp_rom driver esp_lcd
    EMBED_FILES ${assets})
