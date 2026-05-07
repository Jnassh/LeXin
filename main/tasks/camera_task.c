#include "esp_log.h"
#include "esp_timer.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "camera_task";

#define CAMERA_STATUS_PUBLISH_PERIOD_US 1000000

void camera_task(void *arg)
{
    (void)arg;

    if (camera_port_init() == ESP_OK) {
        xEventGroupSetBits(g_echomate_app.events, APP_EVENT_CAMERA_READY);
    }

    const TickType_t period = pdMS_TO_TICKS(1000 / CONFIG_ECHOMATE_CAMERA_FPS);
    TickType_t last_wake = xTaskGetTickCount();
    int64_t last_status_publish_us = 0;

    camera_status_msg_t status = {0};
    if (camera_port_get_status(&status) == ESP_OK) {
        xQueueOverwrite(g_echomate_app.q_camera_status, &status);
        last_status_publish_us = status.timestamp_us;
    }

    ESP_LOGI(TAG, "started, fps=%d", CONFIG_ECHOMATE_CAMERA_FPS);

    while (true) {
        camera_frame_msg_t frame = {0};
        if (camera_port_capture(&frame) == ESP_OK) {
            xQueueOverwrite(g_echomate_app.q_camera_frames, &frame);
            xQueueOverwrite(g_echomate_app.q_camera_preview, &frame);
        }

        const int64_t now = esp_timer_get_time();
        if (now - last_status_publish_us >= CAMERA_STATUS_PUBLISH_PERIOD_US &&
            camera_port_get_status(&status) == ESP_OK) {
            xQueueOverwrite(g_echomate_app.q_camera_status, &status);
            last_status_publish_us = now;
        }

        vTaskDelayUntil(&last_wake, period);
    }
}
