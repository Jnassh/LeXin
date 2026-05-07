#include "esp_log.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "audio_task";

void audio_task(void *arg)
{
    (void)arg;

    ESP_ERROR_CHECK(audio_port_init());
    ESP_ERROR_CHECK(wakeword_model_init());
    xEventGroupSetBits(g_echomate_app.events, APP_EVENT_AUDIO_READY);

    ESP_LOGI(TAG, "started, sample_rate=%d", CONFIG_ECHOMATE_AUDIO_SAMPLE_RATE);

    int64_t last_dialogue_ts = 0;

    while (true) {
        audio_feature_msg_t features = {0};
        if (audio_port_read_features(&features) == ESP_OK) {
            xQueueOverwrite(g_echomate_app.q_audio_features, &features);
        }

        dialogue_msg_t dialogue;
        if (xQueuePeek(g_echomate_app.q_dialogue, &dialogue, 0) == pdPASS &&
            dialogue.timestamp_us != last_dialogue_ts) {
            (void)audio_port_play_cue(dialogue.voice_cue);
            last_dialogue_ts = dialogue.timestamp_us;
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
