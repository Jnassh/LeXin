#include <inttypes.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_timer.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "vision_ai_task";

#define VISION_STATS_PERIOD_US 1000000
#define VISION_WARNING_PERIOD_US 1000000

void vision_ai_task(void *arg)
{
    (void)arg;

#if CONFIG_ECHOMATE_ENABLE_ESP_WHO && CONFIG_ECHOMATE_ESP_WHO_WAIT_UI_READY
    ESP_LOGI(TAG, "waiting for UI ready before ESP-WHO init");
    xEventGroupWaitBits(g_echomate_app.events,
                        APP_EVENT_UI_READY,
                        pdFALSE,
                        pdTRUE,
                        portMAX_DELAY);
    if (CONFIG_ECHOMATE_ESP_WHO_INIT_DELAY_MS > 0) {
        vTaskDelay(pdMS_TO_TICKS(CONFIG_ECHOMATE_ESP_WHO_INIT_DELAY_MS));
    }
#endif

    esp_err_t model_init_ret = vision_model_init();
    if (model_init_ret != ESP_OK) {
        ESP_LOGW(TAG, "vision model init failed, task continues with fallback paths: %s",
                 esp_err_to_name(model_init_ret));
    }
    xEventGroupSetBits(g_echomate_app.events, APP_EVENT_AI_READY);

    ESP_LOGI(TAG, "started");

    int64_t stats_start_us = esp_timer_get_time();
    uint32_t stats_frames = 0;
    uint32_t stats_preprocess_sum_us = 0;
    uint32_t stats_inference_sum_us = 0;
    uint32_t stats_max_inference_us = 0;
    uint16_t stats_ai_fps_x10 = 0;
    uint32_t stats_avg_preprocess_us = 0;
    uint32_t stats_avg_inference_us = 0;
    uint32_t stats_peak_inference_us = 0;
    uint16_t stats_stale_frames = 0;
    int64_t last_inference_warning_us = 0;
    int64_t last_stale_warning_us = 0;

    while (true) {
        camera_frame_msg_t frame;
        if (xQueueReceive(g_echomate_app.q_camera_frames, &frame, pdMS_TO_TICKS(100)) == pdPASS) {
            camera_frame_msg_t latest = frame;
            uint16_t stale_frames = 0;
            while (xQueueReceive(g_echomate_app.q_camera_frames, &latest, 0) == pdPASS) {
                frame = latest;
                if (stale_frames < UINT16_MAX) {
                    stale_frames++;
                }
            }

            vision_result_msg_t result = {0};
            if (vision_model_run(&frame, &result) == ESP_OK) {
                stats_frames++;
                stats_preprocess_sum_us += result.preprocess_us;
                stats_inference_sum_us += result.inference_us;
                if (result.inference_us > stats_max_inference_us) {
                    stats_max_inference_us = result.inference_us;
                }
                if (stats_stale_frames <= UINT16_MAX - stale_frames) {
                    stats_stale_frames += stale_frames;
                } else {
                    stats_stale_frames = UINT16_MAX;
                }

                const int64_t now = esp_timer_get_time();
                const uint32_t inference_budget_us =
                    (uint32_t)CONFIG_ECHOMATE_VISION_WARN_INFERENCE_MS * 1000U;
                if ((uint32_t)result.inference_us > inference_budget_us &&
                    now - last_inference_warning_us >= VISION_WARNING_PERIOD_US) {
                    ESP_LOGW(TAG, "vision inference over budget: frame=%" PRIu32 " inf=%uus budget=%ums backend=%d",
                             result.frame_id,
                             result.inference_us,
                             CONFIG_ECHOMATE_VISION_WARN_INFERENCE_MS,
                             result.detector_backend);
                    last_inference_warning_us = now;
                }

                if (stale_frames > CONFIG_ECHOMATE_VISION_WARN_STALE_FRAMES &&
                    now - last_stale_warning_us >= VISION_WARNING_PERIOD_US) {
                    ESP_LOGW(TAG, "vision dropped stale frames: frame=%" PRIu32 " stale=%u threshold=%d",
                             result.frame_id,
                             stale_frames,
                             CONFIG_ECHOMATE_VISION_WARN_STALE_FRAMES);
                    last_stale_warning_us = now;
                }

                const int64_t elapsed = now - stats_start_us;
                if (elapsed >= VISION_STATS_PERIOD_US) {
                    stats_ai_fps_x10 = (uint16_t)((stats_frames * 10000000ULL) / (uint64_t)elapsed);
                    stats_avg_preprocess_us = stats_frames ?
                        stats_preprocess_sum_us / stats_frames : 0;
                    stats_avg_inference_us = stats_frames ?
                        stats_inference_sum_us / stats_frames : 0;
                    stats_peak_inference_us = stats_max_inference_us;

                    ESP_LOGI(TAG, "vision fps=%u.%u avg_pre=%uus avg_inf=%uus max_inf=%uus stale=%u",
                             stats_ai_fps_x10 / 10,
                             stats_ai_fps_x10 % 10,
                             stats_avg_preprocess_us,
                             stats_avg_inference_us,
                             stats_peak_inference_us,
                             stats_stale_frames);

                    stats_start_us = now;
                    stats_frames = 0;
                    stats_preprocess_sum_us = 0;
                    stats_inference_sum_us = 0;
                    stats_max_inference_us = 0;
                    stats_stale_frames = 0;
                }

                result.ai_fps_x10 = stats_ai_fps_x10;
                result.avg_preprocess_us = stats_avg_preprocess_us;
                result.avg_inference_us = stats_avg_inference_us;
                result.max_inference_us = stats_peak_inference_us;
                result.stale_frames_dropped = stale_frames;
                if (xQueueOverwrite(g_echomate_app.q_vision_results, &result) != pdPASS) {
                    ESP_LOGW(TAG, "vision result queue overwrite failed");
                }
            }
        }
    }
}
