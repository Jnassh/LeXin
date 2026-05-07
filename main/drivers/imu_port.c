#include "esp_log.h"

#include "echomate_app.h"

static const char *TAG = "imu_port";

esp_err_t imu_port_init(void)
{
    ESP_LOGI(TAG, "IMU backend reserved for board-specific I2C sensor");
    return ESP_OK;
}
