#include <stdio.h>
#include <string.h>

#include "esp_log.h"

#include "echomate_app.h"

static const char *TAG = "dialogue_task";

static void build_dialogue(const emotion_state_msg_t *state, dialogue_msg_t *dialogue)
{
    memset(dialogue, 0, sizeof(*dialogue));
    dialogue->timestamp_us = state->timestamp_us;
    dialogue->emotion = state->emotion;

    switch (state->emotion) {
    case ECHOMATE_EMOTION_HAPPY:
        dialogue->voice_cue = ECHOMATE_VOICE_GREETING;
        dialogue->motion_cue = ECHOMATE_MOTION_SWAY;
        snprintf(dialogue->text, sizeof(dialogue->text), "I see you. That smile looks bright.");
        break;
    case ECHOMATE_EMOTION_ALERT:
        dialogue->voice_cue = ECHOMATE_VOICE_CALMING;
        dialogue->motion_cue = ECHOMATE_MOTION_ALERT;
        snprintf(dialogue->text, sizeof(dialogue->text), "That sounded loud. I am paying attention.");
        break;
    case ECHOMATE_EMOTION_LONELY:
        dialogue->voice_cue = ECHOMATE_VOICE_COMPANION;
        dialogue->motion_cue = ECHOMATE_MOTION_NOD;
        snprintf(dialogue->text, sizeof(dialogue->text), "I am still here when you want to talk.");
        break;
    case ECHOMATE_EMOTION_SLEEPY:
        dialogue->voice_cue = ECHOMATE_VOICE_NONE;
        dialogue->motion_cue = ECHOMATE_MOTION_SLEEP;
        snprintf(dialogue->text, sizeof(dialogue->text), "Resting quietly.");
        break;
    case ECHOMATE_EMOTION_CALM:
    default:
        dialogue->voice_cue = ECHOMATE_VOICE_NONE;
        dialogue->motion_cue = ECHOMATE_MOTION_NONE;
        snprintf(dialogue->text, sizeof(dialogue->text), "Calm and listening.");
        break;
    }
}

void dialogue_task(void *arg)
{
    (void)arg;

    ESP_LOGI(TAG, "started");

    echomate_emotion_t last_emotion = ECHOMATE_EMOTION_CALM;
    int64_t last_state_ts = 0;

    while (true) {
        emotion_state_msg_t state;
        if (xQueuePeek(g_echomate_app.q_emotion_state, &state, pdMS_TO_TICKS(200)) == pdPASS) {
            const bool is_new_state = state.timestamp_us != last_state_ts;
            if (is_new_state && state.emotion != last_emotion) {
                dialogue_msg_t dialogue;
                build_dialogue(&state, &dialogue);
                xQueueOverwrite(g_echomate_app.q_dialogue, &dialogue);

                motion_cmd_msg_t motion = {
                    .timestamp_us = state.timestamp_us,
                    .cue = dialogue.motion_cue,
                    .servo0_deg = 90,
                    .servo1_deg = 90,
                    .duration_ms = 500,
                };
                xQueueSend(g_echomate_app.q_motion_cmd, &motion, 0);

                ESP_LOGI(TAG, "%s", dialogue.text);
                last_emotion = state.emotion;
            }
            last_state_ts = state.timestamp_us;
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
