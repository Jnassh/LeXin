#include "esp_log.h"

#include "echomate_app.h"

static const char *TAG = "motion_task";

void motion_task(void *arg)
{
    (void)arg;

    ESP_ERROR_CHECK(imu_port_init());
    ESP_ERROR_CHECK(servo_port_init());

    ESP_LOGI(TAG, "started");

    while (true) {
        motion_cmd_msg_t cmd;
        if (xQueueReceive(g_echomate_app.q_motion_cmd, &cmd, pdMS_TO_TICKS(500)) == pdPASS) {
            (void)servo_port_apply(&cmd);
        }
    }
}
