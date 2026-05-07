#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "echomate_types.h"

#define APP_EVENT_WIFI_READY   BIT0
#define APP_EVENT_CAMERA_READY BIT1
#define APP_EVENT_AUDIO_READY  BIT2
#define APP_EVENT_UI_READY     BIT3
#define APP_EVENT_AI_READY     BIT4

typedef struct {
    EventGroupHandle_t events;
    QueueHandle_t q_camera_frames;
    QueueHandle_t q_camera_preview;
    QueueHandle_t q_camera_status;
    QueueHandle_t q_vision_results;
    QueueHandle_t q_audio_features;
    QueueHandle_t q_emotion_state;
    QueueHandle_t q_dialogue;
    QueueHandle_t q_motion_cmd;
} echomate_app_t;

extern echomate_app_t g_echomate_app;

void camera_task(void *arg);
void vision_ai_task(void *arg);
void audio_task(void *arg);
void emotion_task(void *arg);
void dialogue_task(void *arg);
void ui_task(void *arg);
void motion_task(void *arg);
void network_task(void *arg);

esp_err_t camera_port_init(void);
esp_err_t camera_port_capture(camera_frame_msg_t *frame);
esp_err_t camera_port_get_status(camera_status_msg_t *status);
esp_err_t audio_port_init(void);
esp_err_t audio_port_read_features(audio_feature_msg_t *features);
esp_err_t audio_port_play_cue(echomate_voice_cue_t cue);
esp_err_t lcd_port_init(void);
int lcd_port_width(void);
int lcd_port_height(void);
uint16_t lcd_port_rgb565(uint8_t r, uint8_t g, uint8_t b);
bool lcd_port_frame_swap_enabled(void);
uint16_t *lcd_port_get_back_buffer(void);
esp_err_t lcd_port_present_back_buffer(void);
esp_err_t lcd_port_fill_rect(int x, int y, int width, int height, uint16_t color);
esp_err_t lcd_port_draw_bitmap(int x, int y, int width, int height, const uint16_t *pixels);
esp_err_t touch_port_init(void);
esp_err_t touch_port_read(touch_sample_msg_t *sample);
esp_err_t imu_port_init(void);
esp_err_t servo_port_init(void);
esp_err_t servo_port_apply(const motion_cmd_msg_t *cmd);
esp_err_t wifi_port_init(void);

esp_err_t vision_model_init(void);
void vision_model_get_status(vision_pipeline_status_t *status);
esp_err_t vision_input_prepare(const camera_frame_msg_t *frame, vision_input_frame_t *input);
esp_err_t face_detector_adapter_init(void);
void face_detector_adapter_get_status(face_detector_status_t *status);
esp_err_t face_detector_adapter_run(const vision_input_frame_t *input, face_detection_result_t *face);
esp_err_t vision_model_run(const camera_frame_msg_t *frame, vision_result_msg_t *result);
esp_err_t wakeword_model_init(void);
esp_err_t emotion_engine_init(void);
esp_err_t emotion_engine_update(const vision_result_msg_t *vision,
                                const audio_feature_msg_t *audio,
                                emotion_state_msg_t *state);
esp_err_t echomate_ui_init(void);
esp_err_t echomate_ui_render(const emotion_state_msg_t *state, const dialogue_msg_t *dialogue);
esp_err_t echomate_ui_render_vision(const vision_result_msg_t *vision);
esp_err_t echomate_ui_render_touch(const touch_sample_msg_t *touch);
esp_err_t echomate_ui_render_camera(const camera_status_msg_t *status);
esp_err_t echomate_ui_render_camera_preview(const camera_frame_msg_t *frame);
esp_err_t echomate_ui_render_system(const system_status_msg_t *status);

const char *echomate_emotion_to_string(echomate_emotion_t emotion);
