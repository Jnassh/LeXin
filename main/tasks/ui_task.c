#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "echomate_app.h"
#include "echomate_config.h"
#include "expression_adapter.h"

static const char *TAG = "ui_task";

#define UI_CAMERA_PREVIEW_PERIOD_US (1000000 / CONFIG_ECHOMATE_CAMERA_PREVIEW_FPS)
#define UI_LOOP_PERIOD_MS           10
#define UI_SYSTEM_STATUS_PERIOD_US  1000000

static void build_system_status(bool touch_ready, system_status_msg_t *status)
{
    memset(status, 0, sizeof(*status));
    status->timestamp_us = esp_timer_get_time();
    status->ready_bits = (uint32_t)xEventGroupGetBits(g_echomate_app.events);
    status->touch_ready = touch_ready;
    status->lcd_ready = (status->ready_bits & APP_EVENT_UI_READY) != 0;
    status->camera_driver_enabled = CONFIG_ECHOMATE_ENABLE_CAMERA_DRIVER;
    status->audio_driver_enabled = CONFIG_ECHOMATE_ENABLE_AUDIO_DRIVER;
    status->servo_enabled = CONFIG_ECHOMATE_ENABLE_SERVO &&
        CONFIG_ECHOMATE_SERVO0_GPIO >= 0 &&
        CONFIG_ECHOMATE_SERVO1_GPIO >= 0;
    status->wifi_enabled = CONFIG_ECHOMATE_ENABLE_WIFI;
    status->ai_model_enabled = CONFIG_ECHOMATE_ENABLE_ESP_WHO || CONFIG_ECHOMATE_ENABLE_ESP_DL;
    face_detector_status_t face_status = {0};
    vision_pipeline_status_t vision_status = {0};
    expression_adapter_status_t expression_status = {0};
    face_detector_adapter_get_status(&face_status);
    vision_model_get_status(&vision_status);
    expression_adapter_get_status(&expression_status);
    status->ai_requested_backend = face_status.requested_backend;
    status->ai_active_backend = face_status.active_backend;
    status->ai_real_backend_available = face_status.real_backend_available;
    status->ai_esp_who_headers_available = face_status.esp_who_headers_available;
    status->ai_esp_dl_headers_available = face_status.esp_dl_headers_available;
    status->ai_wait_ui_ready = CONFIG_ECHOMATE_ENABLE_ESP_WHO && CONFIG_ECHOMATE_ESP_WHO_WAIT_UI_READY;
    status->ai_init_delay_ms = CONFIG_ECHOMATE_ENABLE_ESP_WHO ? CONFIG_ECHOMATE_ESP_WHO_INIT_DELAY_MS : 0;
    status->ai_inference_interval = CONFIG_ECHOMATE_ENABLE_ESP_WHO ?
        CONFIG_ECHOMATE_ESP_WHO_INFERENCE_INTERVAL : 1;
    status->ai_init_result = face_status.init_result;
    status->ai_run_attempted = face_status.run_attempted;
    status->ai_run_result = face_status.run_result;
    status->ai_run_fail_count = face_status.run_fail_count;
    status->ai_detector_call_count = face_status.detector_call_count;
    status->ai_run_call_count = face_status.run_call_count;
    status->vision_frame_count = vision_status.frame_count;
    status->vision_preprocess_ok_count = vision_status.preprocess_ok_count;
    status->vision_preprocess_fail_count = vision_status.preprocess_fail_count;
    status->expression_requested_backend = expression_status.requested_backend;
    status->expression_active_backend = expression_status.active_backend;
    status->expression_heuristic_enabled = expression_status.heuristic_enabled;
    status->expression_esp_dl_enabled = expression_status.esp_dl_enabled;
    status->expression_esp_dl_headers_available = expression_status.esp_dl_headers_available;
    status->expression_esp_dl_model_embedded = expression_status.esp_dl_model_embedded;
    status->expression_real_backend_available = expression_status.real_backend_available;
    status->expression_init_result = expression_status.init_result;
    status->expression_run_attempted = expression_status.run_attempted;
    status->expression_run_result = expression_status.run_result;
    status->expression_run_fail_count = expression_status.run_fail_count;
    status->expression_classify_count = expression_status.classify_count;
    status->expression_happy_count = expression_status.happy_count;
    status->expression_neutral_count = expression_status.neutral_count;
    status->expression_sad_count = expression_status.sad_count;
    status->expression_unknown_count = expression_status.unknown_count;
    status->expression_last = expression_status.last_expression;
    status->expression_raw = expression_status.raw_expression;
    status->expression_mean_luma = expression_status.last_mean_luma;
    status->expression_contrast = expression_status.last_contrast;
    status->expression_upper_luma = expression_status.last_upper_luma;
    status->expression_lower_luma = expression_status.last_lower_luma;
    status->expression_upper_contrast = expression_status.last_upper_contrast;
    status->expression_lower_contrast = expression_status.last_lower_contrast;
    status->expression_mouth_luma = expression_status.last_mouth_luma;
    status->expression_mouth_contrast = expression_status.last_mouth_contrast;
    status->expression_model_input_width = expression_status.model_input_width;
    status->expression_model_input_height = expression_status.model_input_height;
    status->expression_model_input_channels = expression_status.model_input_channels;
    status->expression_model_input_format = expression_status.model_input_format;
    status->expression_last_inference_us = expression_status.last_inference_us;
    status->expression_last_confidence = expression_status.last_confidence;
    status->expression_score_neutral = expression_status.score_neutral;
    status->expression_score_happy = expression_status.score_happy;
    status->expression_score_sad = expression_status.score_sad;
    status->ai_init_heap_before = face_status.init_heap_before;
    status->ai_init_heap_after = face_status.init_heap_after;
    status->ai_fallback_reason = face_status.fallback_reason;
    status->free_heap = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_8BIT);
    status->min_free_heap = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
}

static bool system_status_changed(const system_status_msg_t *a, const system_status_msg_t *b)
{
    return a->ready_bits != b->ready_bits ||
        a->touch_ready != b->touch_ready ||
        a->lcd_ready != b->lcd_ready ||
        a->camera_driver_enabled != b->camera_driver_enabled ||
        a->audio_driver_enabled != b->audio_driver_enabled ||
        a->servo_enabled != b->servo_enabled ||
        a->wifi_enabled != b->wifi_enabled ||
        a->ai_model_enabled != b->ai_model_enabled ||
        a->ai_requested_backend != b->ai_requested_backend ||
        a->ai_active_backend != b->ai_active_backend ||
        a->ai_real_backend_available != b->ai_real_backend_available ||
        a->ai_esp_who_headers_available != b->ai_esp_who_headers_available ||
        a->ai_esp_dl_headers_available != b->ai_esp_dl_headers_available ||
        a->ai_wait_ui_ready != b->ai_wait_ui_ready ||
        a->ai_init_delay_ms != b->ai_init_delay_ms ||
        a->ai_inference_interval != b->ai_inference_interval ||
        a->ai_init_result != b->ai_init_result ||
        a->ai_run_attempted != b->ai_run_attempted ||
        a->ai_run_result != b->ai_run_result ||
        a->ai_run_fail_count != b->ai_run_fail_count ||
        a->ai_detector_call_count != b->ai_detector_call_count ||
        a->ai_run_call_count != b->ai_run_call_count ||
        a->vision_frame_count != b->vision_frame_count ||
        a->vision_preprocess_ok_count != b->vision_preprocess_ok_count ||
        a->vision_preprocess_fail_count != b->vision_preprocess_fail_count ||
        a->expression_requested_backend != b->expression_requested_backend ||
        a->expression_active_backend != b->expression_active_backend ||
        a->expression_heuristic_enabled != b->expression_heuristic_enabled ||
        a->expression_esp_dl_enabled != b->expression_esp_dl_enabled ||
        a->expression_esp_dl_headers_available != b->expression_esp_dl_headers_available ||
        a->expression_esp_dl_model_embedded != b->expression_esp_dl_model_embedded ||
        a->expression_real_backend_available != b->expression_real_backend_available ||
        a->expression_init_result != b->expression_init_result ||
        a->expression_run_result != b->expression_run_result ||
        a->expression_run_fail_count != b->expression_run_fail_count ||
        a->expression_last_confidence != b->expression_last_confidence ||
        (a->expression_last_inference_us / 1000U) != (b->expression_last_inference_us / 1000U) ||
        a->expression_score_neutral != b->expression_score_neutral ||
        a->expression_score_happy != b->expression_score_happy ||
        a->expression_score_sad != b->expression_score_sad ||
        (a->expression_contrast / 4U) != (b->expression_contrast / 4U) ||
        (a->expression_mouth_contrast / 4U) != (b->expression_mouth_contrast / 4U) ||
        (a->expression_upper_contrast / 4U) != (b->expression_upper_contrast / 4U) ||
        (a->expression_lower_contrast / 4U) != (b->expression_lower_contrast / 4U) ||
        (a->ai_init_heap_before / 1024U) != (b->ai_init_heap_before / 1024U) ||
        (a->ai_init_heap_after / 1024U) != (b->ai_init_heap_after / 1024U) ||
        a->ai_fallback_reason != b->ai_fallback_reason ||
        (a->free_heap / 1024U) != (b->free_heap / 1024U) ||
        (a->min_free_heap / 1024U) != (b->min_free_heap / 1024U);
}

void ui_task(void *arg)
{
    (void)arg;

    ESP_ERROR_CHECK(lcd_port_init());
    bool touch_enabled = false;
    esp_err_t touch_ret = touch_port_init();
    if (touch_ret == ESP_OK) {
        touch_enabled = true;
    } else {
        ESP_LOGW(TAG, "touch disabled for this run: %s", esp_err_to_name(touch_ret));
    }

    esp_err_t ui_ret = echomate_ui_init();
    if (ui_ret != ESP_OK) {
        ESP_LOGW(TAG, "UI drawing init failed, continuing task: %s", esp_err_to_name(ui_ret));
    }
    xEventGroupSetBits(g_echomate_app.events, APP_EVENT_UI_READY);

    ESP_LOGI(TAG, "started, camera_preview_fps=%d", CONFIG_ECHOMATE_CAMERA_PREVIEW_FPS);

    dialogue_msg_t latest_dialogue = {0};
    camera_status_msg_t latest_camera = {0};
    vision_result_msg_t latest_vision = {0};
    int64_t last_dialogue_ts = 0;
    int64_t last_camera_ts = 0;
    uint32_t last_vision_frame_id = 0;
    int64_t last_preview_render_us = 0;
    int64_t last_system_render_us = 0;
    system_status_msg_t last_system_status = {0};
    bool touch_was_down = false;
    uint16_t last_touch_x = 0;
    uint16_t last_touch_y = 0;
    int64_t last_touch_log_us = 0;

    while (true) {
        emotion_state_msg_t state;
        system_status_msg_t system_status;
        build_system_status(touch_enabled, &system_status);
        if (system_status.timestamp_us - last_system_render_us >= UI_SYSTEM_STATUS_PERIOD_US ||
            system_status_changed(&system_status, &last_system_status)) {
            (void)echomate_ui_render_system(&system_status);
            last_system_status = system_status;
            last_system_render_us = system_status.timestamp_us;
        }

        if (xQueuePeek(g_echomate_app.q_dialogue, &latest_dialogue, 0) == pdPASS &&
            latest_dialogue.timestamp_us != last_dialogue_ts) {
            (void)echomate_ui_render(NULL, &latest_dialogue);
            last_dialogue_ts = latest_dialogue.timestamp_us;
        }

        if (xQueuePeek(g_echomate_app.q_camera_status, &latest_camera, 0) == pdPASS &&
            latest_camera.timestamp_us != last_camera_ts) {
            (void)echomate_ui_render_camera(&latest_camera);
            last_camera_ts = latest_camera.timestamp_us;
        }

        if (xQueuePeek(g_echomate_app.q_vision_results, &latest_vision, 0) == pdPASS &&
            latest_vision.frame_id != last_vision_frame_id) {
            (void)echomate_ui_render_vision(&latest_vision);
            last_vision_frame_id = latest_vision.frame_id;
        }

        camera_frame_msg_t preview_frame = {0};
        if (xQueueReceive(g_echomate_app.q_camera_preview, &preview_frame, 0) == pdPASS &&
            preview_frame.timestamp_us - last_preview_render_us >= UI_CAMERA_PREVIEW_PERIOD_US) {
            (void)echomate_ui_render_camera_preview(&preview_frame);
            last_preview_render_us = preview_frame.timestamp_us;
        }

        if (xQueuePeek(g_echomate_app.q_emotion_state, &state, 0) == pdPASS) {
            (void)echomate_ui_render(&state, &latest_dialogue);
        }

        if (touch_enabled) {
            touch_sample_msg_t touch = {0};
            esp_err_t read_ret = touch_port_read(&touch);
            if (read_ret == ESP_OK) {
                if (touch.touched) {
                    const int dx = abs((int)touch.x[0] - (int)last_touch_x);
                    const int dy = abs((int)touch.y[0] - (int)last_touch_y);
                    const bool moved = dx > 8 || dy > 8;
                    const bool log_period_elapsed = touch.timestamp_us - last_touch_log_us > 250000;
                    if (!touch_was_down || moved || log_period_elapsed) {
                        ESP_LOGI(TAG, "touch points=%u x=%u y=%u strength=%u",
                                 touch.point_count, touch.x[0], touch.y[0], touch.strength[0]);
                        (void)echomate_ui_render_touch(&touch);
                        last_touch_x = touch.x[0];
                        last_touch_y = touch.y[0];
                        last_touch_log_us = touch.timestamp_us;
                    }
                    touch_was_down = true;
                } else if (touch_was_down) {
                    ESP_LOGI(TAG, "touch released");
                    (void)echomate_ui_render_touch(&touch);
                    touch_was_down = false;
                }
            } else if (read_ret != ESP_ERR_TIMEOUT) {
                ESP_LOGW(TAG, "touch read failed: %s", esp_err_to_name(read_ret));
                touch_enabled = false;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(UI_LOOP_PERIOD_MS));
    }
}
