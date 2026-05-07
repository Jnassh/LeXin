#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "echomate_app.h"
#include "echomate_config.h"

#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "bsp/display.h"
#endif

static const char *TAG = "lcd_port";

#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
#define LCD_COLOR_BAR_HEIGHT      8

static esp_lcd_panel_handle_t s_panel;
static bsp_lcd_handles_t s_bsp_lcd_handles;
static SemaphoreHandle_t s_refresh_done_sem;
static uint16_t *s_frame_buffers[CONFIG_BSP_LCD_DPI_BUFFER_NUMS];
static uint8_t s_front_fb_index;
static uint8_t s_back_fb_index;
static bool s_frame_swap_enabled;

static bool lcd_port_refresh_done_cb(esp_lcd_panel_handle_t panel,
                                     esp_lcd_dpi_panel_event_data_t *edata,
                                     void *user_ctx)
{
    (void)panel;
    (void)edata;
    (void)user_ctx;

    BaseType_t higher_priority_woken = pdFALSE;
    if (s_refresh_done_sem) {
        xSemaphoreGiveFromISR(s_refresh_done_sem, &higher_priority_woken);
    }
    return higher_priority_woken == pdTRUE;
}

static esp_err_t lcd_port_panel_draw_bitmap_retry(int x_start,
                                                  int y_start,
                                                  int x_end,
                                                  int y_end,
                                                  const uint16_t *pixels)
{
    esp_err_t ret = ESP_OK;

    for (int attempt = 0; attempt < 30; ++attempt) {
        ret = esp_lcd_panel_draw_bitmap(s_panel, x_start, y_start, x_end, y_end, pixels);
        if (ret != ESP_ERR_INVALID_STATE) {
            return ret;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }

    return ret;
}

uint16_t lcd_port_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}

int lcd_port_width(void)
{
    return BSP_LCD_H_RES;
}

int lcd_port_height(void)
{
    return BSP_LCD_V_RES;
}

bool lcd_port_frame_swap_enabled(void)
{
    return s_frame_swap_enabled;
}

uint16_t *lcd_port_get_back_buffer(void)
{
    if (!s_frame_swap_enabled) {
        return NULL;
    }
    return s_frame_buffers[s_back_fb_index];
}

esp_err_t lcd_port_present_back_buffer(void)
{
    ESP_RETURN_ON_FALSE(s_panel, ESP_ERR_INVALID_STATE, TAG, "LCD panel is not initialized");
    ESP_RETURN_ON_FALSE(s_frame_swap_enabled, ESP_ERR_NOT_SUPPORTED, TAG, "LCD frame swap is disabled");

    while (xSemaphoreTake(s_refresh_done_sem, 0) == pdTRUE) {
    }

    uint16_t *present_fb = s_frame_buffers[s_back_fb_index];
    ESP_RETURN_ON_FALSE(present_fb, ESP_ERR_INVALID_STATE, TAG, "LCD back frame buffer is NULL");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_draw_bitmap(s_panel,
                                                  0,
                                                  0,
                                                  BSP_LCD_H_RES,
                                                  BSP_LCD_V_RES,
                                                  present_fb),
                        TAG, "present LCD back buffer failed");

    const uint8_t old_front = s_front_fb_index;
    s_front_fb_index = s_back_fb_index;
    s_back_fb_index = old_front;

    if (xSemaphoreTake(s_refresh_done_sem, pdMS_TO_TICKS(40)) != pdTRUE) {
        ESP_LOGW(TAG, "LCD present timed out waiting for refresh boundary");
    }

    return ESP_OK;
}

esp_err_t lcd_port_draw_bitmap(int x, int y, int width, int height, const uint16_t *pixels)
{
    ESP_RETURN_ON_FALSE(s_panel, ESP_ERR_INVALID_STATE, TAG, "LCD panel is not initialized");
    ESP_RETURN_ON_FALSE(pixels, ESP_ERR_INVALID_ARG, TAG, "bitmap pixels are NULL");
    ESP_RETURN_ON_FALSE(width > 0 && height > 0, ESP_ERR_INVALID_ARG, TAG, "invalid bitmap size");

    if (x < 0 || y < 0 || x + width > BSP_LCD_H_RES || y + height > BSP_LCD_V_RES) {
        return ESP_ERR_INVALID_ARG;
    }

    return lcd_port_panel_draw_bitmap_retry(x, y, x + width, y + height, pixels);
}

esp_err_t lcd_port_fill_rect(int x, int y, int width, int height, uint16_t color)
{
    ESP_RETURN_ON_FALSE(s_panel, ESP_ERR_INVALID_STATE, TAG, "LCD panel is not initialized");
    ESP_RETURN_ON_FALSE(width > 0 && height > 0, ESP_ERR_INVALID_ARG, TAG, "invalid rectangle size");

    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    if (x >= BSP_LCD_H_RES || y >= BSP_LCD_V_RES || width <= 0 || height <= 0) {
        return ESP_OK;
    }
    if (x + width > BSP_LCD_H_RES) {
        width = BSP_LCD_H_RES - x;
    }
    if (y + height > BSP_LCD_V_RES) {
        height = BSP_LCD_V_RES - y;
    }

    const int chunk_h = LCD_COLOR_BAR_HEIGHT;
    const size_t buf_pixels = (size_t)width * chunk_h;
    uint16_t *buf = heap_caps_malloc(buf_pixels * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!buf) {
        buf = heap_caps_malloc(buf_pixels * sizeof(uint16_t), MALLOC_CAP_8BIT);
    }
    ESP_RETURN_ON_FALSE(buf, ESP_ERR_NO_MEM, TAG, "no memory for LCD fill buffer");

    for (size_t i = 0; i < buf_pixels; ++i) {
        buf[i] = color;
    }

    esp_err_t ret = ESP_OK;
    for (int row = 0; row < height; row += chunk_h) {
        const int draw_h = (row + chunk_h <= height) ? chunk_h : (height - row);
        ret = lcd_port_panel_draw_bitmap_retry(x, y + row, x + width, y + row + draw_h, buf);
        if (ret != ESP_OK) {
            break;
        }
    }

    free(buf);
    return ret;
}

static esp_err_t lcd_port_draw_color_bars(void)
{
    const int width = BSP_LCD_H_RES;
    const int height = BSP_LCD_V_RES;
    const int chunk_h = LCD_COLOR_BAR_HEIGHT;
    const size_t buf_pixels = (size_t)width * chunk_h;

    ESP_LOGI(TAG, "LCD step: allocate RGB565 color bar line buffer, %u bytes",
             (unsigned)(buf_pixels * sizeof(uint16_t)));
    uint16_t *buf = heap_caps_malloc(buf_pixels * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!buf) {
        ESP_LOGW(TAG, "LCD step: internal DMA buffer failed, trying 8-bit capable heap");
        buf = heap_caps_malloc(buf_pixels * sizeof(uint16_t), MALLOC_CAP_8BIT);
    }
    ESP_RETURN_ON_FALSE(buf, ESP_ERR_NO_MEM, TAG, "no memory for LCD color bar buffer");

    const uint16_t colors[] = {
        lcd_port_rgb565(255, 255, 255),
        lcd_port_rgb565(255, 255, 0),
        lcd_port_rgb565(0, 255, 255),
        lcd_port_rgb565(0, 255, 0),
        lcd_port_rgb565(255, 0, 255),
        lcd_port_rgb565(255, 0, 0),
        lcd_port_rgb565(0, 0, 255),
        lcd_port_rgb565(0, 0, 0),
    };
    const int bar_w = width / (int)(sizeof(colors) / sizeof(colors[0]));

    ESP_LOGI(TAG, "LCD step: draw framebuffer RGB565 color bars");
    for (int y = 0; y < height; y += chunk_h) {
        const int draw_h = (y + chunk_h <= height) ? chunk_h : (height - y);
        for (int row = 0; row < draw_h; ++row) {
            for (int x = 0; x < width; ++x) {
                int color_index = x / bar_w;
                if (color_index >= (int)(sizeof(colors) / sizeof(colors[0]))) {
                    color_index = (int)(sizeof(colors) / sizeof(colors[0])) - 1;
                }
                buf[row * width + x] = colors[color_index];
            }
        }
        ESP_RETURN_ON_ERROR(lcd_port_panel_draw_bitmap_retry(0, y, width, y + draw_h, buf),
                            TAG, "draw color bars failed");
    }

    free(buf);
    return ESP_OK;
}
#endif

esp_err_t lcd_port_init(void)
{
#if CONFIG_ECHOMATE_ENABLE_LCD_MIPI_DSI
    if (s_panel) {
        ESP_LOGI(TAG, "LCD step: panel already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "initializing BSP display for ESP32-P4 Function EV Board");
    ESP_LOGI(TAG, "LCD diag config: bsp_h=%d bsp_v=%d lanes=%d bitrate=%dMbps framebuffer_bars=%d dsi_pattern=0",
             BSP_LCD_H_RES,
             BSP_LCD_V_RES,
             BSP_LCD_MIPI_DSI_LANE_NUM,
             BSP_LCD_MIPI_DSI_LANE_BITRATE_MBPS,
             CONFIG_ECHOMATE_LCD_TEST_PATTERN);

    bsp_display_config_t display_config = {
        .hdmi_resolution = BSP_HDMI_RES_NONE,
        .dsi_bus = {
            .phy_clk_src = 0,
            .lane_bit_rate_mbps = BSP_LCD_MIPI_DSI_LANE_BITRATE_MBPS,
        },
    };

    ESP_LOGI(TAG, "LCD step: BSP display_new_with_handles");
    ESP_RETURN_ON_ERROR(bsp_display_new_with_handles(&display_config, &s_bsp_lcd_handles),
                        TAG, "BSP display init failed");
    s_panel = s_bsp_lcd_handles.panel;
    ESP_LOGI(TAG, "LCD step: BSP display initialized, panel=%p", s_panel);

#if CONFIG_BSP_LCD_DPI_BUFFER_NUMS >= 2
    s_refresh_done_sem = xSemaphoreCreateBinary();
    ESP_RETURN_ON_FALSE(s_refresh_done_sem, ESP_ERR_NO_MEM, TAG, "create LCD refresh semaphore failed");

    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_get_frame_buffer(s_panel,
                                                           2,
                                                           (void **)&s_frame_buffers[0],
                                                           (void **)&s_frame_buffers[1]),
                        TAG, "get LCD frame buffers failed");
    s_front_fb_index = 0;
    s_back_fb_index = 1;
    s_frame_swap_enabled = true;

    esp_lcd_dpi_panel_event_callbacks_t callbacks = {
        .on_refresh_done = lcd_port_refresh_done_cb,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_register_event_callbacks(s_panel, &callbacks, NULL),
                        TAG, "register LCD refresh callback failed");
    ESP_LOGI(TAG, "LCD frame swap enabled: fb0=%p fb1=%p",
             s_frame_buffers[0],
             s_frame_buffers[1]);
#else
    ESP_LOGW(TAG, "LCD frame swap disabled: CONFIG_BSP_LCD_DPI_BUFFER_NUMS=%d",
             CONFIG_BSP_LCD_DPI_BUFFER_NUMS);
#endif

#if CONFIG_BSP_LCD_USE_DMA2D
    ESP_LOGI(TAG, "LCD step: disable DMA2D for direct framebuffer UI");
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_disable_dma2d(s_panel),
                        TAG, "disable LCD DMA2D failed");
#endif

    ESP_LOGI(TAG, "LCD step: turn display on if supported");
    esp_err_t disp_on_ret = esp_lcd_panel_disp_on_off(s_panel, true);
    if (disp_on_ret == ESP_ERR_NOT_SUPPORTED) {
        ESP_LOGW(TAG, "LCD step: display on/off is not supported by this panel, continue");
    } else {
        ESP_RETURN_ON_ERROR(disp_on_ret, TAG, "panel display on failed");
        ESP_LOGI(TAG, "LCD step: display on done");
    }

    ESP_LOGI(TAG, "LCD step: turn backlight on");
    ESP_RETURN_ON_ERROR(bsp_display_backlight_on(), TAG, "backlight on failed");
    ESP_LOGI(TAG, "LCD step: backlight on done");

#if CONFIG_ECHOMATE_LCD_TEST_PATTERN
    ESP_LOGI(TAG, "LCD step: draw framebuffer color bars");
    ESP_RETURN_ON_ERROR(lcd_port_draw_color_bars(), TAG, "LCD color bar draw failed");
    ESP_LOGI(TAG, "framebuffer RGB565 color bars drawn");

    ESP_LOGI(TAG, "LCD step: DSI host test pattern disabled; framebuffer output remains active");
#endif

    ESP_LOGI(TAG, "LCD ready through BSP: %dx%d RGB565", BSP_LCD_H_RES, BSP_LCD_V_RES);
#elif CONFIG_ECHOMATE_ENABLE_LVGL
    ESP_LOGW(TAG, "LVGL path enabled, but real LCD backend is disabled");
#else
    ESP_LOGI(TAG, "using log-only UI backend");
#endif
    return ESP_OK;
}
