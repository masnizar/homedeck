// Timer — kitchen / focus timer with presets, a ring and a chime from the speaker.
#include <stdio.h>
#include "ui.h"

static int f_total = 25 * 60;        // seconds
static uint32_t f_started;           // lv_tick at start, 0 = not running
static int f_left_paused = 25 * 60;
static lv_obj_t *f_arc, *f_time, *f_state, *f_go;

static int left_now(void) {
    if (!f_started) return f_left_paused;
    int left = f_left_paused - (int)(lv_tick_elaps(f_started) / 1000);
    return left < 0 ? 0 : left;
}

static void preset(lv_event_t *e) {
    f_total = f_left_paused = (int)(intptr_t)lv_event_get_user_data(e) * 60;
    f_started = 0;
}

static void go(lv_event_t *e) {
    (void)e;
    if (f_started) { f_left_paused = left_now(); f_started = 0; }
    else if (f_left_paused > 0) f_started = lv_tick_get();
}

void focus_start(int minutes) {
    f_total = f_left_paused = minutes * 60;
    f_started = lv_tick_get();
}

void focus_cancel(void) { f_started = 0; f_left_paused = f_total; }
int focus_left(void) { return f_started ? left_now() : -1; }

static void reset(lv_event_t *e) {
    (void)e;
    f_started = 0;
    f_left_paused = f_total;
}

static void build(lv_obj_t *body) {
    f_arc = lv_arc_create(body);
    lv_obj_set_size(f_arc, 440, 440);
    lv_obj_set_pos(f_arc, 60, 40);
    lv_arc_set_rotation(f_arc, 270);
    lv_arc_set_bg_angles(f_arc, 0, 360);
    lv_arc_set_range(f_arc, 0, 1000);
    lv_obj_remove_style(f_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(f_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(f_arc, 18, 0);
    lv_obj_set_style_arc_width(f_arc, 18, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(f_arc, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_arc_color(f_arc, lv_color_hex(A_FOCUS), LV_PART_INDICATOR);
    f_time = ui_label(body, &font_num, C_TEXT, "");
    f_state = ui_label(body, &font_m, C_MUTED, "");
    lv_obj_t *c = ui_card(body, 564, 40, 348, 440);
    ui_text_at(c, 24, 20, &font_s, C_MUTED, T("PRESETS"));
    static const int mins[6] = {1, 5, 10, 15, 25, 45};
    for (int i = 0; i < 6; i++) {
        char b[16];
        snprintf(b, sizeof b, T("%d min"), mins[i]);
        ui_button(c, 24 + (i % 2) * 156, 52 + (i / 2) * 76, 144, 64, NULL, b, A_FOCUS, preset, (void *)(intptr_t)mins[i]);
    }
    f_go = ui_button(c, 24, 290, 300, 64, IC_PLAY, T("Start"), A_FOCUS, go, NULL);
    ui_button(c, 24, 364, 300, 56, IC_ROTATE_CCW, T("Reset"), A_STATUS, reset, NULL);
}

// runs on every screen (shell timer), so a timer set by voice still rings
void focus_poll(void) {
    if (f_started && left_now() == 0) {
        f_started = 0;
        f_left_paused = 0;
        svc_beep(1);
    }
}

static void tick(void) {
    int left = left_now();
    char b[24];
    snprintf(b, sizeof b, "%d:%02d", left / 60, left % 60);
    ui_set_text(f_time, b);
    lv_obj_align_to(f_time, f_arc, LV_ALIGN_CENTER, 0, -14);
    ui_set_text(f_state, f_started ? T("running") : left == 0 ? T("done") : left < f_total ? T("paused") : T("ready"));
    lv_obj_align_to(f_state, f_arc, LV_ALIGN_CENTER, 0, 56);
    lv_arc_set_value(f_arc, f_total ? left * 1000 / f_total : 0);
    lv_obj_t *ic = lv_obj_get_child(f_go, 0), *tx = lv_obj_get_child(f_go, 1);
    ui_set_text(ic, f_started ? IC_PAUSE : IC_PLAY);
    ui_set_text(tx, f_started ? T("Pause") : T("Start"));
}

const app_t APP_FOCUS = {"focus", N_("Timer"), IC_TIMER, N_("Kitchen and focus timer with presets and a chime"),
                         A_FOCUS, build, tick, false, false};
