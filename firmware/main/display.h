#pragma once
#include <stdbool.h>
#include "esp_check.h"
#include "esp_err.h"

esp_err_t display_init(void);          // LCD + GT911 touch + backlight + LVGL task
bool display_lock(int timeout_ms);     // hold while touching LVGL objects from another task
void display_unlock(void);
void display_set_brightness(int pct);
