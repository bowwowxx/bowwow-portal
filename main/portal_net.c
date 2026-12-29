#include "portal_net.h"
#include "portal_ui.h"
#include "cJSON.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include <string.h>
#include <sys/time.h>

#define BODY_MAX (16 * 1024)
static const char *TAG = "portal_net";
static EventGroupHandle_t events;     /* bit0：已取得 IP */

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) xEventGroupSetBits(events, 1);
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) xEventGroupClearBits(events, 1);
}

/* 0：主要 Wi-Fi，1：備用 Wi-Fi */
static void use_wifi(int which)
{
    wifi_config_t wifi = {0};
    strlcpy((char *)wifi.sta.ssid, which ? CONFIG_PORTAL_WIFI2_SSID : CONFIG_PORTAL_WIFI_SSID, sizeof wifi.sta.ssid);
    strlcpy((char *)wifi.sta.password, which ? CONFIG_PORTAL_WIFI2_PASSWORD : CONFIG_PORTAL_WIFI_PASSWORD, sizeof wifi.sta.password);
    ESP_LOGI(TAG, "Using %s Wi-Fi", which ? "backup" : "primary");
    esp_wifi_disconnect();
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_STA, &wifi));
    esp_wifi_connect();
}

/* 成功時 body 是完整的 JSON 字串 */
static bool fetch(char *body)
{
    esp_http_client_config_t config = {.url = CONFIG_PORTAL_URL, .timeout_ms = 4000};
    esp_http_client_handle_t http = esp_http_client_init(&config);
    if (!http) return false;
    esp_http_client_set_header(http, "Authorization", "Bearer " CONFIG_PORTAL_TOKEN);
    bool ok = false;
    if (esp_http_client_open(http, 0) == ESP_OK) {
        int64_t length = esp_http_client_fetch_headers(http);
        int code = esp_http_client_get_status_code(http);
        if (code == 200 && length > 0 && length < BODY_MAX) {
            int n = esp_http_client_read_response(http, body, BODY_MAX - 1);
            body[n > 0 ? n : 0] = 0;
            ok = n == length;
        }
        if (!ok) ESP_LOGW(TAG, "HTTP %d, length %d", code, (int)length);
    }
    esp_http_client_cleanup(http);
    return ok;
}

static void task(void *arg)
{
    char *body = heap_caps_malloc(BODY_MAX, MALLOC_CAP_SPIRAM);
    assert(body);
    int failures = 0, no_ip = 0, which = 0;
    const bool backup = strlen(CONFIG_PORTAL_WIFI2_SSID) > 0;
    for (;;) {
        bool ok = false;
        if (xEventGroupWaitBits(events, 1, pdFALSE, pdTRUE, pdMS_TO_TICKS(5000)) & 1) {
            ok = fetch(body);
            no_ip = 0;
        } else if (++no_ip % 3 == 0 && backup) {
            use_wifi(which = !which);     /* 約 30 秒連不上就換另一組 */
        } else {
            esp_wifi_connect();
        }
        if (ok) {
            cJSON *j = cJSON_Parse(body);
            const cJSON *epoch = cJSON_GetObjectItem(j, "epoch");
            if (cJSON_IsNumber(epoch)) {
                struct timeval tv = {.tv_sec = (time_t)epoch->valuedouble};
                if (llabs((long long)time(NULL) - tv.tv_sec) > 2) settimeofday(&tv, NULL);
            }
            cJSON_Delete(j);
        }
        failures = ok ? 0 : failures + 1;
        /* 偶爾一次失敗不要閃畫面，連續三次才算離線 */
        if ((ok || failures == 3) && esp_lv_adapter_lock(-1) == ESP_OK) {
            portal_ui_update(ok ? body : NULL);
            esp_lv_adapter_unlock();
        }
        /* 用備用 Wi-Fi 又讀不到 Mac mini 時，約每分鐘回頭試主要 Wi-Fi */
        if (which == 1 && no_ip == 0 && failures >= 12) {
            use_wifi(which = 0);
            failures = 3;
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

void portal_net_start(void)
{
    if (!strlen(CONFIG_PORTAL_WIFI_SSID)) {
        ESP_LOGE(TAG, "Wi-Fi not configured: run tools/configure.sh");
        return;
    }
    events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    use_wifi(0);
    xTaskCreate(task, "portal_net", 8192, NULL, 4, NULL);
}
