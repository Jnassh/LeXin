#include <inttypes.h>

#include "esp_log.h"

#include "echomate_app.h"

static const char *TAG = "emotion_task";

void emotion_task(void *arg)
{
    (void)arg;

    ESP_ERROR_CHECK(emotion_engine_init());
    ESP_LOGI(TAG, "started");

    vision_result_msg_t latest_vision = {0};
    audio_feature_msg_t latest_audio = {0};
    echomate_emotion_t last_emotion = ECHOMATE_EMOTION_CALM;

    while (true) {
        (void)xQueuePeek(g_echomate_app.q_vision_results, &latest_vision, 0);
        (void)xQueuePeek(g_echomate_app.q_audio_features, &latest_audio, 0);

        emotion_state_msg_t state = {0};
        if (emotion_engine_update(&latest_vision, &latest_audio, &state) == ESP_OK) {
            xQueueOverwrite(g_echomate_app.q_emotion_state, &state);

            if (state.emotion != last_emotion) {
                ESP_LOGI(TAG, "emotion=%s confidence=%u reasons=0x%08" PRIx32,
                         echomate_emotion_to_string(state.emotion),
                         state.confidence,
                         state.reason_flags);
                last_emotion = state.emotion;
            }
        }

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
