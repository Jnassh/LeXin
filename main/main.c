#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "echomate";

echomate_app_t g_echomate_app;

static esp_err_t create_ipc_objects(void)
{
    memset(&g_echomate_app, 0, sizeof(g_echomate_app));

    g_echomate_app.events = xEventGroupCreate();
    g_echomate_app.q_camera_frames = xQueueCreate(1, sizeof(camera_frame_msg_t));
    g_echomate_app.q_camera_preview = xQueueCreate(1, sizeof(camera_frame_msg_t));
    g_echomate_app.q_camera_status = xQueueCreate(1, sizeof(camera_status_msg_t));
    g_echomate_app.q_vision_results = xQueueCreate(1, sizeof(vision_result_msg_t));
    g_echomate_app.q_audio_features = xQueueCreate(1, sizeof(audio_feature_msg_t));
    g_echomate_app.q_emotion_state = xQueueCreate(1, sizeof(emotion_state_msg_t));
    g_echomate_app.q_dialogue = xQueueCreate(1, sizeof(dialogue_msg_t));
    g_echomate_app.q_motion_cmd = xQueueCreate(6, sizeof(motion_cmd_msg_t));

    if (!g_echomate_app.events ||
        !g_echomate_app.q_camera_frames ||
        !g_echomate_app.q_camera_preview ||
        !g_echomate_app.q_camera_status ||
        !g_echomate_app.q_vision_results ||
        !g_echomate_app.q_audio_features ||
        !g_echomate_app.q_emotion_state ||
        !g_echomate_app.q_dialogue ||
        !g_echomate_app.q_motion_cmd) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

static void create_task_checked(TaskFunction_t task,
                                const char *name,
                                uint32_t stack_words,
                                UBaseType_t priority,
                                BaseType_t core_id)
{
    BaseType_t ok = xTaskCreatePinnedToCore(task, name, stack_words, NULL, priority, NULL, core_id);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to create task %s", name);
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "EchoMate booting on ESP32-P4");
    ESP_LOGI(TAG, "EchoMate firmware: LCD bring-up v2, built %s %s", __DATE__, __TIME__);
    ESP_LOGI(TAG, "Firmware marker: ECHOMATE_LCD_DIAG_V2");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(create_ipc_objects());

    create_task_checked(network_task, "network_task", ECHOMATE_STACK_NETWORK, ECHOMATE_PRIO_NETWORK, 0);
    create_task_checked(ui_task, "ui_task", ECHOMATE_STACK_UI, ECHOMATE_PRIO_UI, 1);
    create_task_checked(camera_task, "camera_task", ECHOMATE_STACK_CAMERA, ECHOMATE_PRIO_CAMERA, 0);
    create_task_checked(audio_task, "audio_task", ECHOMATE_STACK_AUDIO, ECHOMATE_PRIO_AUDIO, 0);
    create_task_checked(emotion_task, "emotion_task", ECHOMATE_STACK_EMOTION, ECHOMATE_PRIO_EMOTION, 1);
    create_task_checked(dialogue_task, "dialogue_task", ECHOMATE_STACK_DIALOGUE, ECHOMATE_PRIO_DIALOGUE, 1);
    create_task_checked(motion_task, "motion_task", ECHOMATE_STACK_MOTION, ECHOMATE_PRIO_MOTION, 0);
    create_task_checked(vision_ai_task, "vision_ai_task", ECHOMATE_STACK_VISION, ECHOMATE_PRIO_VISION, 1);

    ESP_LOGI(TAG, "EchoMate task framework started");
}
