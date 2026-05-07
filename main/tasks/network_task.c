#include "esp_log.h"

#include "echomate_app.h"

static const char *TAG = "network_task";

void network_task(void *arg)
{
    (void)arg;

    ESP_ERROR_CHECK(wifi_port_init());
    xEventGroupSetBits(g_echomate_app.events, APP_EVENT_WIFI_READY);

    ESP_LOGI(TAG, "started");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
