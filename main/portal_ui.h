#pragma once
#include <stdbool.h>
/* 建立城市畫面。set_backlight 供「關螢幕」使用，可為 NULL。 */
void portal_ui_create(void (*set_backlight)(bool on));
/* 套用 /api/status 的 JSON；NULL 代表連不上 Mac mini。呼叫前要先鎖住 LVGL。 */
void portal_ui_update(const char *json);
