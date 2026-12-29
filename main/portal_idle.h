#pragma once
#include <stdbool.h>
/* 待機小動畫。要在城市底圖之後、招牌和居民之前呼叫，招牌和居民才會蓋在上面。 */
void portal_idle_create(void);
/* on：城市是否在動。backup_ok：備份正常時光點才出場。 */
void portal_idle_run(bool on, bool backup_ok);
