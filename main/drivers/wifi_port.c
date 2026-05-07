#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "wifi_port";

esp_err_t wifi_port_init(void)
{
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "esp_netif_init failed");
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

#if CONFIG_ECHOMATE_ENABLE_WIFI
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&cfg), TAG, "esp_wifi_init failed");
    ESP_LOGI(TAG, "Wi-Fi initialized; credentials/cloud transport are not configured yet");
#else
    ESP_LOGI(TAG, "Wi-Fi disabled; cloud API path is stubbed");
#endif

    return ESP_OK;
}
