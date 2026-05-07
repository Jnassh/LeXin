#include "esp_log.h"
#include "esp_timer.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "audio_port";

static uint32_t s_audio_tick;

esp_err_t audio_port_init(void)
{
#if CONFIG_ECHOMATE_ENABLE_AUDIO_DRIVER
    ESP_LOGW(TAG, "real I2S/codec path is reserved for board-specific setup");
#else
    ESP_LOGI(TAG, "using stub audio features");
#endif
    return ESP_OK;
}

esp_err_t audio_port_read_features(audio_feature_msg_t *features)
{
    if (!features) {
        return ESP_ERR_INVALID_ARG;
    }

    s_audio_tick++;
    const uint32_t phase = s_audio_tick % 2000U;
    const bool loud = phase >= 260U && phase < 290U;
    const bool wake = phase == 10U;

    features->timestamp_us = esp_timer_get_time();
    features->wake_word_detected = wake;
    features->command = wake ? ECHOMATE_COMMAND_WAKE : ECHOMATE_COMMAND_NONE;
    features->amplitude = loud ? 26000 : 1800;
    features->speaking_rate_wpm = wake ? 120 : 0;

    return ESP_OK;
}

esp_err_t audio_port_play_cue(echomate_voice_cue_t cue)
{
    if (cue != ECHOMATE_VOICE_NONE) {
        ESP_LOGI(TAG, "voice cue=%d", cue);
    }
    return ESP_OK;
}
