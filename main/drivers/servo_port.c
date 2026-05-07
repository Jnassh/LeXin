#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_log.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "servo_port";

#define SERVO_FREQ_HZ 50
#define SERVO_TIMER LEDC_TIMER_0
#define SERVO_MODE LEDC_LOW_SPEED_MODE
#define SERVO_RES LEDC_TIMER_14_BIT
#define SERVO_MAX_DUTY ((1U << 14) - 1U)

#if CONFIG_ECHOMATE_ENABLE_SERVO
static uint32_t angle_to_duty(uint8_t angle)
{
    const uint32_t pulse_us = CONFIG_ECHOMATE_SERVO_MIN_US +
        ((uint32_t)angle * (CONFIG_ECHOMATE_SERVO_MAX_US - CONFIG_ECHOMATE_SERVO_MIN_US)) / 180U;
    return (pulse_us * SERVO_MAX_DUTY) / 20000U;
}

static esp_err_t set_angle(ledc_channel_t channel, uint8_t angle)
{
    uint32_t duty = angle_to_duty(angle);
    ESP_RETURN_ON_ERROR(ledc_set_duty(SERVO_MODE, channel, duty), TAG, "set duty failed");
    return ledc_update_duty(SERVO_MODE, channel);
}
#endif

esp_err_t servo_port_init(void)
{
#if CONFIG_ECHOMATE_ENABLE_SERVO
    if (CONFIG_ECHOMATE_SERVO0_GPIO < 0 || CONFIG_ECHOMATE_SERVO1_GPIO < 0) {
        ESP_LOGW(TAG, "servo enabled but GPIOs are not configured");
        return ESP_OK;
    }

    ledc_timer_config_t timer = {
        .speed_mode = SERVO_MODE,
        .duty_resolution = SERVO_RES,
        .timer_num = SERVO_TIMER,
        .freq_hz = SERVO_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "timer init failed");

    ledc_channel_config_t servo0 = {
        .gpio_num = CONFIG_ECHOMATE_SERVO0_GPIO,
        .speed_mode = SERVO_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = SERVO_TIMER,
        .duty = angle_to_duty(90),
        .hpoint = 0,
    };
    ledc_channel_config_t servo1 = servo0;
    servo1.gpio_num = CONFIG_ECHOMATE_SERVO1_GPIO;
    servo1.channel = LEDC_CHANNEL_1;

    ESP_RETURN_ON_ERROR(ledc_channel_config(&servo0), TAG, "servo0 init failed");
    ESP_RETURN_ON_ERROR(ledc_channel_config(&servo1), TAG, "servo1 init failed");
    ESP_LOGI(TAG, "servo PWM enabled");
#else
    ESP_LOGI(TAG, "servo backend disabled; motion commands will be logged");
#endif
    return ESP_OK;
}

esp_err_t servo_port_apply(const motion_cmd_msg_t *cmd)
{
    if (!cmd) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "motion cue=%d servo0=%u servo1=%u duration=%ums",
             cmd->cue, cmd->servo0_deg, cmd->servo1_deg, cmd->duration_ms);

#if CONFIG_ECHOMATE_ENABLE_SERVO
    if (CONFIG_ECHOMATE_SERVO0_GPIO >= 0 && CONFIG_ECHOMATE_SERVO1_GPIO >= 0) {
        ESP_RETURN_ON_ERROR(set_angle(LEDC_CHANNEL_0, cmd->servo0_deg), TAG, "servo0 move failed");
        ESP_RETURN_ON_ERROR(set_angle(LEDC_CHANNEL_1, cmd->servo1_deg), TAG, "servo1 move failed");
    }
#endif

    return ESP_OK;
}
