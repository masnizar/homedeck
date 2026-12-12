// HomeDeck browser simulator: the same UI built for wasm32-wasi. The page calls
//   sim_init(utc_seconds)          once
//   sim_frame(ms, utc_seconds)     every animation frame; returns 1 when the picture changed
//   sim_touch(x, y, down)          on pointer events (screen pixels)
//   sim_open(index)                open APPS[index] (-1 = the Apps page)
// and reads the RGBA picture at sim_fb() (1024 x 600 x 4 bytes).
#include <stdint.h>
#include <string.h>
#include "lvgl.h"
#include "ui.h"

extern int64_t sim_utc;
extern uint32_t sim_ms;

static uint32_t s_ms;
static uint32_t tick_cb(void) { return s_ms; }
static uint8_t s_rgba[SCR_W * SCR_H * 4];
static int s_dirty;
static int s_tx, s_ty, s_down;

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    const uint16_t *src = (const uint16_t *)px;
    for (int y = a->y1; y <= a->y2; y++) {
        uint8_t *o = &s_rgba[(y * SCR_W + a->x1) * 4];
        for (int x = a->x1; x <= a->x2; x++, src++, o += 4) {
            uint16_t c = *src;
            o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            o[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            o[2] = (uint8_t)((c & 31) * 255 / 31);
            o[3] = 255;
        }
    }
    s_dirty = 1;
    lv_display_flush_ready(d);
}

static void read_touch(lv_indev_t *i, lv_indev_data_t *d) {
    (void)i;
    d->point.x = s_tx;
    d->point.y = s_ty;
    d->state = s_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

__attribute__((export_name("sim_fb"))) uint8_t *sim_fb(void) { return s_rgba; }

__attribute__((export_name("sim_init"))) void sim_init(double utc) {
    sim_utc = (int64_t)utc;
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(SCR_W, SCR_H);
    static uint8_t buf[SCR_W * 120 * 2];
    lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, read_touch);
    ui_start();
}

__attribute__((export_name("sim_frame"))) int sim_frame(double ms, double utc) {
    s_ms = (uint32_t)ms;
    sim_ms = s_ms;
    sim_utc = (int64_t)utc;
    s_dirty = 0;
    lv_timer_handler();
    return s_dirty;
}

__attribute__((export_name("sim_touch"))) void sim_touch(int x, int y, int down) {
    s_tx = x;
    s_ty = y;
    s_down = down;
}

__attribute__((export_name("sim_open"))) void sim_open(int idx) {
    ui_open(idx < 0 || idx >= APP_COUNT ? &APP_APPS : APPS[idx]);
}
