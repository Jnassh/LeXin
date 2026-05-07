#include <stdio.h>
#include <inttypes.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"

#include "echomate_app.h"
#include "echomate_config.h"

static const char *TAG = "echomate_ui";

#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
#define GRID_X 32
#define GRID_Y 104
#define GRID_W 680
#define GRID_H 340
#define CAMERA_TILE_X 48
#define CAMERA_TILE_Y 122
#define EMOTION_TILE_X 384
#define EMOTION_TILE_Y 122
#define TILE_SIZE 304
#define CAMERA_PREVIEW_X 56
#define CAMERA_PREVIEW_Y 178
#define CAMERA_PREVIEW_WIDTH 288
#define CAMERA_PREVIEW_HEIGHT 216
#define CAMERA_PREVIEW_STATUS_H 26
#define SYSTEM_X 736
#define SYSTEM_Y 104
#define SYSTEM_W 256
#define SYSTEM_H 460
#define DIALOGUE_X 32
#define DIALOGUE_Y 454
#define DIALOGUE_W 680
#define DIALOGUE_H 110

static emotion_state_msg_t s_state = {
    .emotion = ECHOMATE_EMOTION_CALM,
    .confidence = 0,
};
static dialogue_msg_t s_dialogue;
static vision_result_msg_t s_vision;
static touch_sample_msg_t s_touch;
static camera_status_msg_t s_camera_status = {
    .backend = ECHOMATE_CAMERA_BACKEND_STUB,
    .state = ECHOMATE_CAMERA_STATE_DISABLED,
};
static system_status_msg_t s_system_status = {
    .camera_driver_enabled = CONFIG_ECHOMATE_ENABLE_CAMERA_DRIVER,
    .audio_driver_enabled = CONFIG_ECHOMATE_ENABLE_AUDIO_DRIVER,
    .servo_enabled = CONFIG_ECHOMATE_ENABLE_SERVO,
    .wifi_enabled = CONFIG_ECHOMATE_ENABLE_WIFI,
    .ai_model_enabled = CONFIG_ECHOMATE_ENABLE_ESP_WHO || CONFIG_ECHOMATE_ENABLE_ESP_DL,
};
static uint16_t s_camera_preview[CAMERA_PREVIEW_WIDTH * CAMERA_PREVIEW_HEIGHT];
static bool s_touch_valid;
static bool s_vision_valid;
static bool s_camera_valid;
static bool s_camera_preview_valid;
static uint16_t *s_draw_canvas;

static uint16_t s_bg;
static uint16_t s_panel;
static uint16_t s_panel_alt;
static uint16_t s_text;
static uint16_t s_muted;
static uint16_t s_green;
static uint16_t s_amber;
static uint16_t s_red;

static uint16_t gray_to_rgb565(uint8_t gray)
{
    return lcd_port_rgb565(gray, gray, gray);
}

static esp_err_t ui_draw_bitmap(int x, int y, int width, int height, const uint16_t *pixels)
{
    ESP_RETURN_ON_FALSE(pixels, ESP_ERR_INVALID_ARG, TAG, "bitmap pixels are NULL");
    ESP_RETURN_ON_FALSE(width > 0 && height > 0, ESP_ERR_INVALID_ARG, TAG, "invalid bitmap size");

    if (!s_draw_canvas) {
        return lcd_port_draw_bitmap(x, y, width, height, pixels);
    }

    if (x < 0 || y < 0 || x + width > lcd_port_width() || y + height > lcd_port_height()) {
        return ESP_ERR_INVALID_ARG;
    }

    for (int row = 0; row < height; ++row) {
        memcpy(&s_draw_canvas[(y + row) * lcd_port_width() + x],
               &pixels[row * width],
               (size_t)width * sizeof(uint16_t));
    }

    return ESP_OK;
}

static esp_err_t ui_fill_rect(int x, int y, int width, int height, uint16_t color)
{
    if (!s_draw_canvas) {
        return lcd_port_fill_rect(x, y, width, height, color);
    }

    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    if (x >= lcd_port_width() || y >= lcd_port_height() || width <= 0 || height <= 0) {
        return ESP_OK;
    }
    if (x + width > lcd_port_width()) {
        width = lcd_port_width() - x;
    }
    if (y + height > lcd_port_height()) {
        height = lcd_port_height() - y;
    }

    for (int row = 0; row < height; ++row) {
        uint16_t *line = &s_draw_canvas[(y + row) * lcd_port_width() + x];
        for (int col = 0; col < width; ++col) {
            line[col] = color;
        }
    }

    return ESP_OK;
}

static esp_err_t ui_draw_and_present(esp_err_t (*draw_fn)(void))
{
    if (!lcd_port_frame_swap_enabled()) {
        return draw_fn();
    }

    s_draw_canvas = lcd_port_get_back_buffer();
    ESP_RETURN_ON_FALSE(s_draw_canvas, ESP_ERR_INVALID_STATE, TAG, "LCD back buffer unavailable");
    esp_err_t ret = draw_fn();
    s_draw_canvas = NULL;
    if (ret != ESP_OK) {
        return ret;
    }

    ESP_RETURN_ON_ERROR(lcd_port_present_back_buffer(), TAG, "LCD present failed");

    s_draw_canvas = lcd_port_get_back_buffer();
    ESP_RETURN_ON_FALSE(s_draw_canvas, ESP_ERR_INVALID_STATE, TAG, "LCD mirror buffer unavailable");
    ret = draw_fn();
    s_draw_canvas = NULL;
    return ret;
}

static const uint8_t *font_rows(char ch)
{
    static const uint8_t blank[7] = {0, 0, 0, 0, 0, 0, 0};

    switch (ch) {
    case 'A': { static const uint8_t r[7] = {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}; return r; }
    case 'B': { static const uint8_t r[7] = {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e}; return r; }
    case 'C': { static const uint8_t r[7] = {0x0f, 0x10, 0x10, 0x10, 0x10, 0x10, 0x0f}; return r; }
    case 'D': { static const uint8_t r[7] = {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e}; return r; }
    case 'E': { static const uint8_t r[7] = {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}; return r; }
    case 'F': { static const uint8_t r[7] = {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10}; return r; }
    case 'G': { static const uint8_t r[7] = {0x0f, 0x10, 0x10, 0x13, 0x11, 0x11, 0x0f}; return r; }
    case 'H': { static const uint8_t r[7] = {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}; return r; }
    case 'I': { static const uint8_t r[7] = {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1f}; return r; }
    case 'J': { static const uint8_t r[7] = {0x01, 0x01, 0x01, 0x01, 0x11, 0x11, 0x0e}; return r; }
    case 'K': { static const uint8_t r[7] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}; return r; }
    case 'L': { static const uint8_t r[7] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f}; return r; }
    case 'M': { static const uint8_t r[7] = {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11}; return r; }
    case 'N': { static const uint8_t r[7] = {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}; return r; }
    case 'O': { static const uint8_t r[7] = {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}; return r; }
    case 'P': { static const uint8_t r[7] = {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10}; return r; }
    case 'Q': { static const uint8_t r[7] = {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d}; return r; }
    case 'R': { static const uint8_t r[7] = {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11}; return r; }
    case 'S': { static const uint8_t r[7] = {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e}; return r; }
    case 'T': { static const uint8_t r[7] = {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}; return r; }
    case 'U': { static const uint8_t r[7] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}; return r; }
    case 'V': { static const uint8_t r[7] = {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04}; return r; }
    case 'W': { static const uint8_t r[7] = {0x11, 0x11, 0x11, 0x15, 0x15, 0x1b, 0x11}; return r; }
    case 'X': { static const uint8_t r[7] = {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11}; return r; }
    case 'Y': { static const uint8_t r[7] = {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04}; return r; }
    case 'Z': { static const uint8_t r[7] = {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f}; return r; }
    case '0': { static const uint8_t r[7] = {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e}; return r; }
    case '1': { static const uint8_t r[7] = {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e}; return r; }
    case '2': { static const uint8_t r[7] = {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f}; return r; }
    case '3': { static const uint8_t r[7] = {0x1e, 0x01, 0x01, 0x0e, 0x01, 0x01, 0x1e}; return r; }
    case '4': { static const uint8_t r[7] = {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02}; return r; }
    case '5': { static const uint8_t r[7] = {0x1f, 0x10, 0x10, 0x1e, 0x01, 0x01, 0x1e}; return r; }
    case '6': { static const uint8_t r[7] = {0x07, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e}; return r; }
    case '7': { static const uint8_t r[7] = {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}; return r; }
    case '8': { static const uint8_t r[7] = {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e}; return r; }
    case '9': { static const uint8_t r[7] = {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x1c}; return r; }
    case ':': { static const uint8_t r[7] = {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}; return r; }
    case '-': { static const uint8_t r[7] = {0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00}; return r; }
    case '.': { static const uint8_t r[7] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x0c, 0x0c}; return r; }
    default:
        return blank;
    }
}

static char to_font_char(char ch)
{
    if (ch >= 'a' && ch <= 'z') {
        return (char)(ch - 'a' + 'A');
    }
    if (ch == '_' || ch == ',' || ch == '!') {
        return ' ';
    }
    return ch;
}

static esp_err_t draw_char(int x, int y, char ch, int scale, uint16_t fg, uint16_t bg)
{
    const int width = 5 * scale;
    const int height = 7 * scale;
    static uint16_t pixels[5 * 7 * 6 * 6];
    ESP_RETURN_ON_FALSE(scale > 0 && scale <= 6, ESP_ERR_INVALID_ARG, TAG, "invalid font scale");

    const uint8_t *rows = font_rows(to_font_char(ch));
    for (int gy = 0; gy < 7; ++gy) {
        for (int sy = 0; sy < scale; ++sy) {
            for (int gx = 0; gx < 5; ++gx) {
                const bool on = (rows[gy] & (1 << (4 - gx))) != 0;
                for (int sx = 0; sx < scale; ++sx) {
                    const int px = gx * scale + sx;
                    const int py = gy * scale + sy;
                    pixels[py * width + px] = on ? fg : bg;
                }
            }
        }
    }

    return ui_draw_bitmap(x, y, width, height, pixels);
}

static esp_err_t draw_text(int x, int y, const char *text, int scale, uint16_t fg, uint16_t bg, int max_chars)
{
    const int step = 6 * scale;
    for (int i = 0; text[i] != '\0' && (max_chars <= 0 || i < max_chars); ++i) {
        ESP_RETURN_ON_ERROR(draw_char(x + i * step, y, text[i], scale, fg, bg),
                            TAG, "draw character failed");
    }
    return ESP_OK;
}

static int clamp_int(int value, int min_value, int max_value)
{
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

static uint16_t emotion_color(echomate_emotion_t emotion)
{
    switch (emotion) {
    case ECHOMATE_EMOTION_HAPPY:
        return lcd_port_rgb565(254, 203, 75);
    case ECHOMATE_EMOTION_ALERT:
        return lcd_port_rgb565(241, 91, 76);
    case ECHOMATE_EMOTION_LONELY:
        return lcd_port_rgb565(91, 141, 239);
    case ECHOMATE_EMOTION_SLEEPY:
        return lcd_port_rgb565(142, 118, 212);
    case ECHOMATE_EMOTION_CALM:
    default:
        return lcd_port_rgb565(66, 190, 151);
    }
}

static const char *camera_state_label(const camera_status_msg_t *status)
{
    if (!s_camera_valid || !status) {
        return "CAM WAIT";
    }

    switch (status->state) {
    case ECHOMATE_CAMERA_STATE_INIT:
        return "CAM INIT";
    case ECHOMATE_CAMERA_STATE_OK:
        return status->backend == ECHOMATE_CAMERA_BACKEND_MIPI_CSI ? "CAM OK" : "CAM STUB";
    case ECHOMATE_CAMERA_STATE_ERROR:
        return "CAM ERR";
    case ECHOMATE_CAMERA_STATE_DISABLED:
    default:
        return "CAM OFF";
    }
}

static uint16_t camera_state_color(const camera_status_msg_t *status)
{
    if (!s_camera_valid || !status) {
        return s_amber;
    }

    switch (status->state) {
    case ECHOMATE_CAMERA_STATE_OK:
        return status->backend == ECHOMATE_CAMERA_BACKEND_MIPI_CSI ? s_green : s_amber;
    case ECHOMATE_CAMERA_STATE_ERROR:
        return s_red;
    case ECHOMATE_CAMERA_STATE_INIT:
    case ECHOMATE_CAMERA_STATE_DISABLED:
    default:
        return s_amber;
    }
}

static const char *bayer_pattern_label(echomate_bayer_pattern_t pattern)
{
    switch (pattern) {
    case ECHOMATE_BAYER_GBRG:
        return "GBRG";
    case ECHOMATE_BAYER_GRBG:
        return "GRBG";
    case ECHOMATE_BAYER_RGGB:
        return "RGGB";
    case ECHOMATE_BAYER_BGGR:
    default:
        return "BGGR";
    }
}

static const char *expression_label(echomate_expression_t expression)
{
    switch (expression) {
    case ECHOMATE_EXPRESSION_HAPPY:
        return "HAPPY";
    case ECHOMATE_EXPRESSION_NEUTRAL:
        return "NEUTRAL";
    case ECHOMATE_EXPRESSION_SAD:
        return "SAD";
    case ECHOMATE_EXPRESSION_UNKNOWN:
    default:
        return "UNKNOWN";
    }
}

static const char *gesture_label(echomate_gesture_t gesture)
{
    switch (gesture) {
    case ECHOMATE_GESTURE_WAVE:
        return "WAVE";
    case ECHOMATE_GESTURE_STOP:
        return "STOP";
    case ECHOMATE_GESTURE_NONE:
    default:
        return "NONE";
    }
}

static const char *detector_backend_label(echomate_face_detector_backend_t backend)
{
    switch (backend) {
    case ECHOMATE_FACE_DETECTOR_ESP_WHO:
        return "WHO";
    case ECHOMATE_FACE_DETECTOR_ESP_DL:
        return "DL";
    case ECHOMATE_FACE_DETECTOR_STUB:
        return "STUB";
    case ECHOMATE_FACE_DETECTOR_HEURISTIC:
    default:
        return "HEUR";
    }
}

static const char *expression_backend_short_label(echomate_expression_backend_t backend)
{
    switch (backend) {
    case ECHOMATE_EXPRESSION_BACKEND_ESP_DL:
        return "DL";
    case ECHOMATE_EXPRESSION_BACKEND_HEURISTIC:
        return "H";
    case ECHOMATE_EXPRESSION_BACKEND_STUB:
    default:
        return "S";
    }
}

static const char *ai_status_label(bool ai_ready, bool backend_ok)
{
    if (!ai_ready) {
        return s_system_status.ai_model_enabled && s_system_status.ai_wait_ui_ready ?
            "AI UIWAIT" : "AI WAIT";
    }
    if (s_system_status.ai_requested_backend != s_system_status.ai_active_backend) {
        return "AI FBACK";
    }
    if (s_system_status.ai_real_backend_available) {
        return s_system_status.ai_active_backend == ECHOMATE_FACE_DETECTOR_ESP_WHO ?
            "AI WHO OK" : "AI REAL";
    }
    if (s_system_status.ai_active_backend == ECHOMATE_FACE_DETECTOR_HEURISTIC) {
        return "AI HEUR";
    }
    return backend_ok ? "AI READY" : "AI CHECK";
}

static const char *ai_init_result_label(esp_err_t result)
{
    if (result == ESP_OK) {
        return "OK";
    }
    if (result == ESP_ERR_NOT_SUPPORTED) {
        return "NA";
    }
    return "ERR";
}

static const char *expression_dl_status_label(void)
{
    if (!s_system_status.expression_esp_dl_enabled) {
        return "OFF";
    }
    if (!s_system_status.expression_esp_dl_headers_available) {
        return "NOHDR";
    }
    if (!s_system_status.expression_esp_dl_model_embedded) {
        return "MISS";
    }
    if (s_system_status.expression_real_backend_available) {
        return "OK";
    }
    return "FBACK";
}

static bool subsystem_ready(uint32_t bit)
{
    return (s_system_status.ready_bits & bit) != 0;
}

static uint16_t subsystem_color(bool ready, bool enabled)
{
    if (ready && enabled) {
        return s_green;
    }
    if (ready || enabled) {
        return s_amber;
    }
    return s_muted;
}

static const char *feature_status_label(bool ready, bool enabled, const char *ready_label,
                                        const char *wait_label, const char *stub_label)
{
    if (ready && enabled) {
        return ready_label;
    }
    return enabled ? wait_label : stub_label;
}

static void compact_dialogue(char *dst, size_t dst_size, const char *src)
{
    size_t out = 0;
    for (size_t i = 0; src && src[i] != '\0' && out + 1 < dst_size; ++i) {
        char ch = src[i];
        if (ch >= 'a' && ch <= 'z') {
            ch = (char)(ch - 'a' + 'A');
        }
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == ':' || ch == '-') {
            dst[out++] = ch;
        } else if (ch == '.' || ch == ',' || ch == '!') {
            dst[out++] = ' ';
        }
    }
    dst[out] = '\0';
}

static esp_err_t draw_chip(int x, int y, const char *label, uint16_t color)
{
    ESP_RETURN_ON_ERROR(ui_fill_rect(x, y, 200, 44, color), TAG, "draw chip background failed");
    return draw_text(x + 16, y + 11, label, 3, s_bg, color, 10);
}

static esp_err_t draw_rect_outline(int x, int y, int width, int height, int thickness, uint16_t color)
{
    if (width <= 0 || height <= 0) {
        return ESP_OK;
    }
    if (thickness < 1) {
        thickness = 1;
    }
    if (thickness * 2 > width) {
        thickness = width / 2;
    }
    if (thickness * 2 > height) {
        thickness = height / 2;
    }

    ESP_RETURN_ON_ERROR(ui_fill_rect(x, y, width, thickness, color), TAG, "rect top failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(x, y + height - thickness, width, thickness, color),
                        TAG, "rect bottom failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(x, y, thickness, height, color), TAG, "rect left failed");
    return ui_fill_rect(x + width - thickness, y, thickness, height, color);
}

static void camera_vision_status_text(char *line, size_t line_size)
{
    if (!s_vision_valid) {
        snprintf(line, line_size, "VISION WAIT");
        return;
    }

    const uint32_t inf_us = s_vision.avg_inference_us ?
        s_vision.avg_inference_us : s_vision.inference_us;
    const uint32_t inf_ms = (inf_us + 999U) / 1000U;
    snprintf(line,
             line_size,
             "%s %03u M%03" PRIu32,
             s_vision.face_detected ? "FACE" : "NOFACE",
             s_vision.confidence,
             inf_ms > 999U ? 999U : inf_ms);
}

static esp_err_t draw_camera_vision_status_bar(void)
{
    char line[32];
    const int bar_y = CAMERA_PREVIEW_Y + CAMERA_PREVIEW_HEIGHT - CAMERA_PREVIEW_STATUS_H;
    const uint16_t status_color = s_vision_valid && s_vision.face_detected ? s_amber : s_muted;

    ESP_RETURN_ON_ERROR(ui_fill_rect(CAMERA_PREVIEW_X,
                                     bar_y,
                                     CAMERA_PREVIEW_WIDTH,
                                     CAMERA_PREVIEW_STATUS_H,
                                     s_bg),
                        TAG, "camera vision status background failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(CAMERA_PREVIEW_X,
                                     bar_y,
                                     CAMERA_PREVIEW_WIDTH,
                                     2,
                                     status_color),
                        TAG, "camera vision status accent failed");
    camera_vision_status_text(line, sizeof(line));
    return draw_text(CAMERA_PREVIEW_X + 8,
                     bar_y + 7,
                     line,
                     2,
                     status_color,
                     s_bg,
                     14);
}

static esp_err_t draw_camera_face_box(void)
{
    if (!s_vision_valid || !s_vision.face_detected ||
        s_vision.input_width == 0 || s_vision.input_height == 0 ||
        s_vision.face_width == 0 || s_vision.face_height == 0) {
        return ESP_OK;
    }

    int x = CAMERA_PREVIEW_X +
        ((int)s_vision.face_x * CAMERA_PREVIEW_WIDTH) / s_vision.input_width;
    int y = CAMERA_PREVIEW_Y +
        ((int)s_vision.face_y * CAMERA_PREVIEW_HEIGHT) / s_vision.input_height;
    int width = ((int)s_vision.face_width * CAMERA_PREVIEW_WIDTH) / s_vision.input_width;
    int height = ((int)s_vision.face_height * CAMERA_PREVIEW_HEIGHT) / s_vision.input_height;

    x = clamp_int(x, CAMERA_PREVIEW_X, CAMERA_PREVIEW_X + CAMERA_PREVIEW_WIDTH - 8);
    y = clamp_int(y, CAMERA_PREVIEW_Y, CAMERA_PREVIEW_Y + CAMERA_PREVIEW_HEIGHT - CAMERA_PREVIEW_STATUS_H - 8);
    width = clamp_int(width, 8, CAMERA_PREVIEW_X + CAMERA_PREVIEW_WIDTH - x);
    height = clamp_int(height, 8, CAMERA_PREVIEW_Y + CAMERA_PREVIEW_HEIGHT - CAMERA_PREVIEW_STATUS_H - y);

    ESP_RETURN_ON_ERROR(draw_rect_outline(x, y, width, height, 3, s_amber), TAG, "face box failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(x + 5, y + 5, 56, 22, s_amber), TAG, "face label background failed");
    return draw_text(x + 9, y + 9, "FACE", 2, s_bg, s_amber, 4);
}

static esp_err_t draw_camera_preview(bool draw_frame)
{
    if (draw_frame) {
        const uint16_t border = s_camera_preview_valid ? camera_state_color(&s_camera_status) : s_panel;
        ESP_RETURN_ON_ERROR(ui_fill_rect(CAMERA_PREVIEW_X - 4,
                                         CAMERA_PREVIEW_Y - 4,
                                         CAMERA_PREVIEW_WIDTH + 8,
                                         CAMERA_PREVIEW_HEIGHT + 8,
                                         border),
                            TAG, "camera preview border failed");
    }

    if (s_camera_preview_valid) {
        ESP_RETURN_ON_ERROR(ui_draw_bitmap(CAMERA_PREVIEW_X,
                                           CAMERA_PREVIEW_Y,
                                           CAMERA_PREVIEW_WIDTH,
                                           CAMERA_PREVIEW_HEIGHT,
                                           s_camera_preview),
                            TAG, "camera preview bitmap failed");
        ESP_RETURN_ON_ERROR(draw_camera_face_box(), TAG, "camera face box failed");
        return draw_camera_vision_status_bar();
    }

    ESP_RETURN_ON_ERROR(ui_fill_rect(CAMERA_PREVIEW_X,
                                     CAMERA_PREVIEW_Y,
                                     CAMERA_PREVIEW_WIDTH,
                                     CAMERA_PREVIEW_HEIGHT,
                                     s_bg),
                        TAG, "camera preview blank failed");
    ESP_RETURN_ON_ERROR(draw_text(CAMERA_PREVIEW_X + 34,
                                  CAMERA_PREVIEW_Y + 50,
                                  "NO CAM",
                                  2,
                                  s_muted,
                                  s_bg,
                                  6),
                        TAG, "no camera text failed");
    return draw_camera_vision_status_bar();
}

static esp_err_t draw_camera_preview_without_frame(void)
{
    return draw_camera_preview(false);
}

static esp_err_t draw_camera_tile(void)
{
    ESP_RETURN_ON_ERROR(draw_text(CAMERA_TILE_X,
                                  CAMERA_TILE_Y,
                                  "CAMERA",
                                  3,
                                  s_text,
                                  s_panel,
                                  6),
                        TAG, "camera tile title failed");
    return draw_camera_preview(true);
}

static void camera_detail_text(char *line, size_t line_size)
{
    if (s_camera_status.state == ECHOMATE_CAMERA_STATE_OK &&
        s_camera_status.backend == ECHOMATE_CAMERA_BACKEND_MIPI_CSI) {
        snprintf(line, line_size, "FPS:%02u.%u %04uX%04u",
                 s_camera_status.fps_x10 / 10, s_camera_status.fps_x10 % 10,
                 s_camera_status.width, s_camera_status.height);
    } else if (s_camera_status.state == ECHOMATE_CAMERA_STATE_ERROR) {
        snprintf(line, line_size, "ERR:%04X", (unsigned int)s_camera_status.last_error & 0xffff);
    } else {
        snprintf(line, line_size, "FPS:--.-");
    }
}

static esp_err_t draw_header(void)
{
    const uint16_t emo = emotion_color(s_state.emotion);

    ESP_RETURN_ON_ERROR(ui_fill_rect(0, 0, lcd_port_width(), 76, s_panel), TAG, "header failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(0, 74, lcd_port_width(), 4, emo), TAG, "header line failed");
    ESP_RETURN_ON_ERROR(draw_text(32, 23, "ECHOMATE", 4, s_text, s_panel, 8), TAG, "title failed");
    ESP_RETURN_ON_ERROR(draw_text(300, 31, "EDGE AI COMPANION", 2, s_muted, s_panel, 17), TAG, "subtitle failed");
    ESP_RETURN_ON_ERROR(draw_chip(752, 16, "LCD OK", s_green), TAG, "lcd chip failed");

    return ESP_OK;
}

static esp_err_t draw_emotion_panel(void)
{
    char line[64];
    const char *emotion = echomate_emotion_to_string(s_state.emotion);
    const uint16_t emo = emotion_color(s_state.emotion);

    ESP_RETURN_ON_ERROR(ui_fill_rect(0, 74, lcd_port_width(), 4, emo), TAG, "header accent failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(EMOTION_TILE_X,
                                     EMOTION_TILE_Y,
                                     TILE_SIZE,
                                     TILE_SIZE,
                                     emo),
                        TAG, "emotion panel failed");
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 24,
                                  EMOTION_TILE_Y + 24,
                                  "EMOTION",
                                  3,
                                  s_bg,
                                  emo,
                                  7),
                        TAG, "emotion label failed");
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 24,
                                  EMOTION_TILE_Y + 78,
                                  emotion,
                                  strlen(emotion) > 5 ? 5 : 6,
                                  s_bg,
                                  emo,
                                  8),
                        TAG, "emotion value failed");
    snprintf(line, sizeof(line), "FACE:%s", s_vision_valid && s_vision.face_detected ? "YES" : "NO");
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 28,
                                  EMOTION_TILE_Y + 162,
                                  line,
                                  2,
                                  s_bg,
                                  emo,
                                  8),
                        TAG, "vision face failed");
    snprintf(line, sizeof(line), "EXP:%s", s_vision_valid ? expression_label(s_vision.expression) : "WAIT");
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 28,
                                  EMOTION_TILE_Y + 184,
                                  line,
                                  2,
                                  s_bg,
                                  emo,
                                  12),
                        TAG, "vision expression failed");
    snprintf(line, sizeof(line), "CONF:%03u", s_state.confidence);
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 28,
                                  EMOTION_TILE_Y + 212,
                                  line,
                                  3,
                                  s_bg,
                                  emo,
                                  8),
                        TAG, "confidence failed");
    snprintf(line, sizeof(line), "L%03u M%03u %s",
             s_vision.scene_luma,
             s_vision.scene_motion,
             gesture_label(s_vision.gesture));
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 28,
                                  EMOTION_TILE_Y + 244,
                                  line,
                                  2,
                                  s_bg,
                                  emo,
                                  14),
                        TAG, "vision metrics failed");
    const uint32_t vision_inf_us = s_vision.avg_inference_us ?
        s_vision.avg_inference_us : s_vision.inference_us;
    const uint32_t vision_inf_ms = (vision_inf_us + 999U) / 1000U;
    snprintf(line, sizeof(line), "%s E%s F%02u M%03" PRIu32,
             s_vision_valid ? detector_backend_label(s_vision.detector_backend) : "WAIT",
             expression_backend_short_label(s_system_status.expression_active_backend),
             s_vision.ai_fps_x10 / 10,
             vision_inf_ms > 999U ? 999U : vision_inf_ms);
    ESP_RETURN_ON_ERROR(draw_text(EMOTION_TILE_X + 28,
                                  EMOTION_TILE_Y + 266,
                                  line,
                                  2,
                                  s_bg,
                                  emo,
                                  14),
                        TAG, "vision backend failed");

    return ESP_OK;
}

static esp_err_t draw_camera_status_area(void)
{
    char line[64];

    ESP_RETURN_ON_ERROR(ui_fill_rect(SYSTEM_X + 24,
                                     SYSTEM_Y + 164,
                                     SYSTEM_W - 48,
                                     92,
                                     s_panel_alt),
                        TAG, "camera status clear failed");
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 168,
                                  camera_state_label(&s_camera_status),
                                  3,
                                  camera_state_color(&s_camera_status), s_panel_alt, 8),
                        TAG, "camera status failed");
    camera_detail_text(line, sizeof(line));
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 204,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  17),
                        TAG, "camera detail failed");
    snprintf(line, sizeof(line), "%s R%03u B%03u",
             bayer_pattern_label(s_camera_status.bayer_pattern),
             s_camera_status.awb_r_gain_q8,
             s_camera_status.awb_b_gain_q8);
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 232,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "camera color detail failed");

    return ESP_OK;
}

static esp_err_t draw_camera_status_and_preview(void)
{
    ESP_RETURN_ON_ERROR(draw_camera_status_area(), TAG, "camera status update failed");
    return draw_camera_preview(true);
}

static esp_err_t draw_system_status_area(void)
{
    char line[64];
    char detail[32];
    const bool ai_ready = subsystem_ready(APP_EVENT_AI_READY);
    const bool wifi_ready = subsystem_ready(APP_EVENT_WIFI_READY) && s_system_status.wifi_enabled;
    const bool ai_backend_ok = ai_ready &&
        (!s_system_status.ai_model_enabled || s_system_status.ai_real_backend_available ||
         s_system_status.ai_active_backend == ECHOMATE_FACE_DETECTOR_HEURISTIC);
    const uint16_t ai_color = ai_backend_ok ? s_green : s_amber;

    ESP_RETURN_ON_ERROR(ui_fill_rect(SYSTEM_X + 24,
                                     SYSTEM_Y + 88,
                                     SYSTEM_W - 48,
                                     76,
                                     s_panel_alt),
                        TAG, "system top status clear failed");
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 88,
                                  subsystem_ready(APP_EVENT_UI_READY) ? "LCD OK" : "LCD WAIT",
                                  3,
                                  subsystem_color(subsystem_ready(APP_EVENT_UI_READY), true),
                                  s_panel_alt,
                                  8),
                        TAG, "lcd status failed");
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 128,
                                  s_system_status.touch_ready ? "GT911 OK" : "GT911 OFF",
                                  2,
                                  subsystem_color(s_system_status.touch_ready, true),
                                  s_panel_alt,
                                  8),
                        TAG, "touch status failed");

    ESP_RETURN_ON_ERROR(ui_fill_rect(SYSTEM_X + 24,
                                     SYSTEM_Y + 264,
                                     SYSTEM_W - 48,
                                     216,
                                     s_panel_alt),
                        TAG, "runtime status clear failed");
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 264,
                                  ai_status_label(ai_ready, ai_backend_ok),
                                  2,
                                  ai_color,
                                  s_panel_alt,
                                  9),
                        TAG, "ai status failed");
    snprintf(line, sizeof(line), "REQ:%s ACT:%s",
             detector_backend_label(s_system_status.ai_requested_backend),
             detector_backend_label(s_system_status.ai_active_backend));
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 288,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "ai backend status failed");
    if (s_system_status.ai_model_enabled) {
        snprintf(detail, sizeof(detail), "I:%s V:%03" PRIu32,
                 ai_init_result_label(s_system_status.ai_init_result),
                 s_system_status.vision_frame_count % 1000U);
    } else {
        snprintf(detail, sizeof(detail), "AI:OFF V:%03" PRIu32,
                 s_system_status.vision_frame_count % 1000U);
    }
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 312,
                                  detail,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "ai headers status failed");
    snprintf(line, sizeof(line), "D%03" PRIu32 " W%03" PRIu32 " F%02u",
             s_system_status.ai_detector_call_count % 1000U,
             s_system_status.ai_run_call_count % 1000U,
             s_system_status.ai_run_fail_count);
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 336,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "ai init status failed");
    snprintf(line, sizeof(line), "M%03u U%03u L%03u",
             s_system_status.expression_mouth_contrast,
             s_system_status.expression_upper_contrast,
             s_system_status.expression_lower_contrast);
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 360,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "expression metric status failed");
    snprintf(line, sizeof(line), "EXP:%s I:%s",
             expression_backend_short_label(s_system_status.expression_active_backend),
             ai_init_result_label(s_system_status.expression_init_result));
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 384,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "expression backend status failed");
    snprintf(line, sizeof(line), "DL:%s T%03" PRIu32,
             expression_dl_status_label(),
             (s_system_status.expression_last_inference_us + 999U) / 1000U);
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 408,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "expression inference status failed");
    snprintf(line, sizeof(line), "N%03d H%03d S%03d",
             s_system_status.expression_score_neutral,
             s_system_status.expression_score_happy,
             s_system_status.expression_score_sad);
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 432,
                                  line,
                                  2,
                                  s_muted,
                                  s_panel_alt,
                                  14),
                        TAG, "expression score status failed");
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 456,
                                  s_system_status.servo_enabled ? "SERVO ON" : "SERVO OFF",
                                  2,
                                  subsystem_color(s_system_status.servo_enabled,
                                                  CONFIG_ECHOMATE_ENABLE_SERVO),
                                  s_panel_alt,
                                  9),
                        TAG, "servo status failed");

    snprintf(line, sizeof(line), "%s H:%04uK",
             feature_status_label(wifi_ready, s_system_status.wifi_enabled, "WIFI", "NET WAIT", "NET OFF"),
             (unsigned int)(s_system_status.free_heap / 1024U));
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 480,
                                  line,
                                  2,
                                  subsystem_color(wifi_ready, s_system_status.wifi_enabled),
                                  s_panel_alt,
                                  17),
                        TAG, "network heap status failed");

    return ESP_OK;
}

static esp_err_t draw_system_panel(void)
{
    ESP_RETURN_ON_ERROR(ui_fill_rect(SYSTEM_X, SYSTEM_Y, SYSTEM_W, SYSTEM_H, s_panel_alt),
                        TAG, "system panel failed");
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 24,
                                  "SYSTEM",
                                  3,
                                  s_text,
                                  s_panel_alt,
                                  6),
                        TAG, "system label failed");
    ESP_RETURN_ON_ERROR(draw_system_status_area(), TAG, "system status area failed");
    ESP_RETURN_ON_ERROR(draw_camera_status_area(), TAG, "camera status area failed");

    return ESP_OK;
}

static esp_err_t draw_dialogue_panel(void)
{
    char line[64];

    ESP_RETURN_ON_ERROR(ui_fill_rect(DIALOGUE_X,
                                     DIALOGUE_Y,
                                     DIALOGUE_W,
                                     DIALOGUE_H,
                                     s_panel),
                        TAG, "dialogue panel failed");
    ESP_RETURN_ON_ERROR(draw_text(DIALOGUE_X + 24,
                                  DIALOGUE_Y + 20,
                                  "RESPONSE",
                                  2,
                                  s_muted,
                                  s_panel,
                                  8),
                        TAG, "response label failed");
    compact_dialogue(line, sizeof(line), s_dialogue.text[0] ? s_dialogue.text : "READY");
    ESP_RETURN_ON_ERROR(draw_text(DIALOGUE_X + 24,
                                  DIALOGUE_Y + 58,
                                  line,
                                  3,
                                  s_text,
                                  s_panel,
                                  35),
                        TAG, "response text failed");

    return ESP_OK;
}

static esp_err_t draw_touch_panel(void)
{
    char line[64];

    ESP_RETURN_ON_ERROR(ui_fill_rect(SYSTEM_X + 24,
                                     SYSTEM_Y + 388,
                                     SYSTEM_W - 48,
                                     50,
                                     s_panel_alt),
                        TAG, "touch panel failed");
    if (s_touch_valid && s_touch.touched) {
        snprintf(line, sizeof(line), "T:%u X:%04u Y:%04u",
                 s_touch.point_count, s_touch.x[0], s_touch.y[0]);
    } else {
        snprintf(line, sizeof(line), "TOUCH:REL");
    }
    ESP_RETURN_ON_ERROR(draw_text(SYSTEM_X + 24,
                                  SYSTEM_Y + 400,
                                  line,
                                  2,
                                  s_text,
                                  s_panel_alt,
                                  17),
                        TAG, "touch text failed");

    return ESP_OK;
}

static esp_err_t draw_screen(void)
{
    ESP_RETURN_ON_ERROR(ui_fill_rect(0, 0, lcd_port_width(), lcd_port_height(), s_bg),
                        TAG, "clear screen failed");
    ESP_RETURN_ON_ERROR(draw_header(), TAG, "header failed");
    ESP_RETURN_ON_ERROR(ui_fill_rect(GRID_X, GRID_Y, GRID_W, GRID_H, s_panel),
                        TAG, "perception grid failed");
    ESP_RETURN_ON_ERROR(draw_camera_tile(), TAG, "camera tile failed");
    ESP_RETURN_ON_ERROR(draw_emotion_panel(), TAG, "emotion panel failed");
    ESP_RETURN_ON_ERROR(draw_system_panel(), TAG, "system panel failed");
    ESP_RETURN_ON_ERROR(draw_dialogue_panel(), TAG, "dialogue panel failed");
    ESP_RETURN_ON_ERROR(draw_touch_panel(), TAG, "touch panel failed");
    return ESP_OK;
}
#endif

esp_err_t echomate_ui_init(void)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    s_bg = lcd_port_rgb565(12, 17, 22);
    s_panel = lcd_port_rgb565(29, 39, 48);
    s_panel_alt = lcd_port_rgb565(23, 31, 39);
    s_text = lcd_port_rgb565(238, 241, 234);
    s_muted = lcd_port_rgb565(143, 157, 164);
    s_green = lcd_port_rgb565(66, 190, 151);
    s_amber = lcd_port_rgb565(247, 185, 85);
    s_red = lcd_port_rgb565(241, 91, 76);

    ESP_LOGI(TAG, "framebuffer UI initialized");
    return ui_draw_and_present(draw_screen);
#elif CONFIG_ECHOMATE_ENABLE_LVGL
    ESP_LOGW(TAG, "LVGL object tree is reserved for the real display integration");
    return ESP_OK;
#else
    ESP_LOGI(TAG, "log-only UI initialized");
    return ESP_OK;
#endif
}

esp_err_t echomate_ui_render(const emotion_state_msg_t *state, const dialogue_msg_t *dialogue)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    esp_err_t ret = ESP_OK;

    if (state && (state->emotion != s_state.emotion ||
                  state->confidence != s_state.confidence ||
                  state->reason_flags != s_state.reason_flags)) {
        s_state = *state;
        ESP_LOGI(TAG, "screen emotion=%s", echomate_emotion_to_string(state->emotion));
        ret = ui_draw_and_present(draw_emotion_panel);
        if (ret != ESP_OK) {
            return ret;
        }
    }

    if (dialogue && dialogue->text[0] != '\0' &&
        strncmp(dialogue->text, s_dialogue.text, sizeof(s_dialogue.text)) != 0) {
        s_dialogue = *dialogue;
        ret = ui_draw_and_present(draw_dialogue_panel);
        if (ret != ESP_OK) {
            return ret;
        }
    }

    return ESP_OK;
#else
    static echomate_emotion_t s_last_emotion = ECHOMATE_EMOTION_CALM;

    if (state && state->emotion != s_last_emotion) {
        ESP_LOGI(TAG, "screen emotion=%s", echomate_emotion_to_string(state->emotion));
        s_last_emotion = state->emotion;
    }

    if (dialogue && dialogue->text[0] != '\0') {
        ESP_LOGD(TAG, "screen text=%s", dialogue->text);
    }

    return ESP_OK;
#endif
}

esp_err_t echomate_ui_render_touch(const touch_sample_msg_t *touch)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (!touch) {
        return ESP_ERR_INVALID_ARG;
    }
    s_touch = *touch;
    s_touch_valid = true;
    return ui_draw_and_present(draw_touch_panel);
#else
    (void)touch;
    return ESP_OK;
#endif
}

esp_err_t echomate_ui_render_vision(const vision_result_msg_t *vision)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (!vision) {
        return ESP_ERR_INVALID_ARG;
    }

    const bool changed = !s_vision_valid ||
        vision->face_detected != s_vision.face_detected ||
        vision->expression != s_vision.expression ||
        vision->gesture != s_vision.gesture ||
        vision->confidence != s_vision.confidence ||
        (vision->face_x / 4U) != (s_vision.face_x / 4U) ||
        (vision->face_y / 4U) != (s_vision.face_y / 4U) ||
        (vision->face_width / 4U) != (s_vision.face_width / 4U) ||
        (vision->face_height / 4U) != (s_vision.face_height / 4U) ||
        (vision->scene_luma / 8U) != (s_vision.scene_luma / 8U) ||
        (vision->scene_motion / 8U) != (s_vision.scene_motion / 8U) ||
        vision->ai_fps_x10 != s_vision.ai_fps_x10 ||
        (vision->avg_inference_us / 16U) != (s_vision.avg_inference_us / 16U);

    s_vision = *vision;
    s_vision_valid = true;

    if (!changed) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(ui_draw_and_present(draw_emotion_panel), TAG, "vision emotion redraw failed");
    return ui_draw_and_present(draw_camera_preview_without_frame);
#else
    (void)vision;
    return ESP_OK;
#endif
}

esp_err_t echomate_ui_render_camera(const camera_status_msg_t *status)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (!status) {
        return ESP_ERR_INVALID_ARG;
    }
    s_camera_status = *status;
    s_camera_valid = true;
    return ui_draw_and_present(draw_camera_status_and_preview);
#else
    (void)status;
    return ESP_OK;
#endif
}

esp_err_t echomate_ui_render_camera_preview(const camera_frame_msg_t *frame)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (!frame || !frame->buffer || frame->width == 0 || frame->height == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    if (frame->format == ECHOMATE_PIXEL_RGB565) {
        const uint16_t *src = (const uint16_t *)frame->buffer;
        const size_t src_pixels = frame->length / sizeof(uint16_t);
        for (int y = 0; y < CAMERA_PREVIEW_HEIGHT; ++y) {
            const uint32_t src_y = ((uint32_t)y * frame->height) / CAMERA_PREVIEW_HEIGHT;
            for (int x = 0; x < CAMERA_PREVIEW_WIDTH; ++x) {
                const uint32_t src_x = ((uint32_t)x * frame->width) / CAMERA_PREVIEW_WIDTH;
                const size_t src_index = (size_t)src_y * frame->width + src_x;
                s_camera_preview[y * CAMERA_PREVIEW_WIDTH + x] =
                    src_index < src_pixels ? src[src_index] : 0;
            }
        }
    } else if (frame->format == ECHOMATE_PIXEL_GRAY8) {
        for (int y = 0; y < CAMERA_PREVIEW_HEIGHT; ++y) {
            const uint32_t src_y = ((uint32_t)y * frame->height) / CAMERA_PREVIEW_HEIGHT;
            for (int x = 0; x < CAMERA_PREVIEW_WIDTH; ++x) {
                const uint32_t src_x = ((uint32_t)x * frame->width) / CAMERA_PREVIEW_WIDTH;
                const size_t src_index = (size_t)src_y * frame->width + src_x;
                const uint8_t gray = src_index < frame->length ? frame->buffer[src_index] : 0;
                s_camera_preview[y * CAMERA_PREVIEW_WIDTH + x] = gray_to_rgb565(gray);
            }
        }
    } else {
        return ESP_ERR_INVALID_ARG;
    }

    s_camera_preview_valid = true;
    return ui_draw_and_present(draw_camera_preview_without_frame);
#else
    (void)frame;
    return ESP_OK;
#endif
}

esp_err_t echomate_ui_render_system(const system_status_msg_t *status)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (!status) {
        return ESP_ERR_INVALID_ARG;
    }
    s_system_status = *status;
    return ui_draw_and_present(draw_system_status_area);
#else
    static uint32_t s_last_ready_bits;

    if (status && status->ready_bits != s_last_ready_bits) {
        ESP_LOGI(TAG, "system ready bits=0x%08" PRIx32 " heap=%" PRIu32 " min=%" PRIu32,
                 status->ready_bits,
                 status->free_heap,
                 status->min_free_heap);
        s_last_ready_bits = status->ready_bits;
    }

    return ESP_OK;
#endif
}
