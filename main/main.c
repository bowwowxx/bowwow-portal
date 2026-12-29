#include "esp_check.h"
#include "esp_lv_adapter.h"
#include "nvs_flash.h"
#include "portal_net.h"
#include "portal_ui.h"
#include "waveshare_rgb_lcd_port.h"
#include <stdlib.h>
#include <time.h>

static void set_backlight(bool on)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(waveshare_rgb_lcd_backlight_set(on));
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    setenv("TZ", "CST-8", 1);
    tzset();

    const esp_lv_adapter_rotation_t rotation = ESP_LV_ADAPTER_ROTATE_0;
    const esp_lv_adapter_tear_avoid_mode_t tear = ESP_LV_ADAPTER_TEAR_AVOID_MODE_DEFAULT_RGB;
    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_touch_handle_t touch = NULL;
    ESP_ERROR_CHECK(waveshare_esp32_s3_rgb_lcd_init(esp_lv_adapter_get_required_frame_buffer_count(tear, rotation), &panel, &touch));

    esp_lv_adapter_config_t config = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    config.task_stack_size = 12 * 1024;
    config.stack_in_psram = true;
    ESP_ERROR_CHECK(esp_lv_adapter_init(&config));
    esp_lv_adapter_display_config_t disp_config = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
        panel, NULL, EXAMPLE_LCD_H_RES, EXAMPLE_LCD_V_RES, rotation);
    disp_config.profile.use_psram = true;
    lv_display_t *disp = esp_lv_adapter_register_display(&disp_config);
    assert(disp);
    esp_lv_adapter_touch_config_t touch_config = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, touch);
    assert(esp_lv_adapter_register_touch(&touch_config));
    ESP_ERROR_CHECK(esp_lv_adapter_start());

    ESP_ERROR_CHECK(esp_lv_adapter_lock(-1));
    portal_ui_create(set_backlight);
    esp_lv_adapter_unlock();
    ESP_ERROR_CHECK(waveshare_rgb_lcd_backlight_on());
    portal_net_start();
}
