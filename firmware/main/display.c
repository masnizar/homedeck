// Display + touch bring-up through ESP Board Manager and esp_lvgl_adapter.
// Adapted from Guition's guition_boards_test/main/test_display.c (MIT License,
// Copyright (c) 2026 Guition contributors).
#include "display.h"
#include <string.h>
#include "driver/ledc.h"
#include "esp_board_manager.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "dev_display_lcd.h"
#include "dev_lcd_touch.h"

static const char *TAG = "display";
static lv_display_t *s_disp;

static esp_err_t read_touch(esp_lcd_touch_handle_t h, esp_lcd_touch_point_data_t *points, uint8_t *count,
                            uint8_t capacity, void *ctx) {
    (void)ctx;
    esp_lcd_touch_point_data_t sample[CONFIG_ESP_LCD_TOUCH_MAX_POINTS] = {0};
    uint8_t n = 0;
    *count = 0;
    esp_err_t ret = esp_lcd_touch_read_data(h);
    if (ret == ESP_OK) ret = esp_lcd_touch_get_data(h, sample, &n, CONFIG_ESP_LCD_TOUCH_MAX_POINTS);
    if (ret == ESP_OK && n && capacity) {  // one finger: no double taps from a palm
        points[0] = sample[0];
        *count = 1;
    }
    return ret;
}

static void touch_init(void) {
    if (!esp_board_manager_check_name("lcd_touch")) return;
    if (esp_board_manager_init_device_by_name("lcd_touch") != ESP_OK) {
        ESP_LOGE(TAG, "touch init failed");
        return;
    }
    dev_lcd_touch_handles_t *t = NULL;
    if (esp_board_manager_get_device_handle("lcd_touch", (void **)&t) != ESP_OK || !t || !t->touch_handle) return;
    esp_lv_adapter_touch_config_t cfg = {
        .disp = s_disp,
        .handle = t->touch_handle,
        .scale = {.x = 1.0f, .y = 1.0f},
        .multi_touch = {.mode = ESP_LV_ADAPTER_TOUCH_MODE_SINGLE, .pointers = 1},
        .callbacks = {.custom_touch_read = read_touch},
    };
    if (!esp_lv_adapter_register_touch(&cfg)) ESP_LOGE(TAG, "touch register failed");
}

esp_err_t display_init(void) {
    ESP_RETURN_ON_ERROR(esp_board_manager_init_device_by_name("display_lcd"), TAG, "LCD");
    dev_display_lcd_handles_t *lcd = NULL;
    dev_display_lcd_config_t *cfg = NULL;
    ESP_RETURN_ON_ERROR(esp_board_manager_get_device_handle("display_lcd", (void **)&lcd), TAG, "LCD handle");
    ESP_RETURN_ON_ERROR(esp_board_manager_get_device_config("display_lcd", (void **)&cfg), TAG, "LCD config");
    ESP_LOGI(TAG, "panel %dx%d (%s)", cfg->lcd_width, cfg->lcd_height, cfg->sub_type);

    esp_lv_adapter_display_config_t dc = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
        lcd->panel_handle, lcd->io_handle, cfg->lcd_width, cfg->lcd_height, ESP_LV_ADAPTER_ROTATE_0);
    dc.profile.use_psram = true;
    dc.profile.buffer_height = cfg->lcd_height;  // the RGB panel scans from PSRAM frame buffers

    esp_lv_adapter_config_t ac = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    ac.stack_in_psram = false;
    ESP_RETURN_ON_ERROR(esp_lv_adapter_init(&ac), TAG, "adapter");
    s_disp = esp_lv_adapter_register_display(&dc);
    if (!s_disp) return ESP_ERR_NO_MEM;
    touch_init();
    if (esp_board_manager_check_name("lcd_brightness"))
        ESP_RETURN_ON_ERROR(esp_board_manager_init_device_by_name("lcd_brightness"), TAG, "backlight");
    return esp_lv_adapter_start();
}

bool display_lock(int timeout_ms) { return esp_lv_adapter_lock(timeout_ms) == ESP_OK; }
void display_unlock(void) { esp_lv_adapter_unlock(); }

void display_set_brightness(int pct) {
    // board_peripherals.yaml: backlight on GPIO52, LEDC low-speed channel 1, 10-bit, 20 kHz
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, (uint32_t)pct * 1023 / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}
