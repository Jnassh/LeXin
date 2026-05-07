#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "echomate_app.h"
#include "echomate_config.h"

#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
#include "bsp/touch.h"
#include "esp_lcd_touch.h"
#endif

static const char *TAG = "touch_port";

#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
static esp_lcd_touch_handle_t s_touch;
#endif

esp_err_t touch_port_init(void)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (s_touch) {
        ESP_LOGI(TAG, "GT911 touch already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "initializing GT911 capacitive touch through BSP");
    ESP_RETURN_ON_ERROR(bsp_touch_new(NULL, &s_touch), TAG, "GT911 touch init failed");
    ESP_LOGI(TAG, "GT911 touch ready");
    return ESP_OK;
#else
    ESP_LOGI(TAG, "touch backend disabled");
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t touch_port_read(touch_sample_msg_t *sample)
{
    ESP_RETURN_ON_FALSE(sample, ESP_ERR_INVALID_ARG, TAG, "sample is NULL");
    memset(sample, 0, sizeof(*sample));
    sample->timestamp_us = esp_timer_get_time();

#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    ESP_RETURN_ON_FALSE(s_touch, ESP_ERR_INVALID_STATE, TAG, "touch not initialized");

    ESP_RETURN_ON_ERROR(esp_lcd_touch_read_data(s_touch), TAG, "touch read failed");

    esp_lcd_touch_point_data_t points[5] = {0};
    uint8_t point_count = 0;
    ESP_RETURN_ON_ERROR(esp_lcd_touch_get_data(s_touch, points, &point_count, 5),
                        TAG, "touch get data failed");

    if (point_count > 5) {
        point_count = 5;
    }
    sample->touched = point_count > 0;
    sample->point_count = point_count;
    for (uint8_t i = 0; i < point_count; ++i) {
        sample->x[i] = points[i].x;
        sample->y[i] = points[i].y;
        sample->strength[i] = points[i].strength;
    }

    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
