// First start — a short wizard on the screen itself: country, city, Wi-Fi (can be skipped), time.
// After it the display runs on its own; every choice can be changed later in Settings.
#include <stdio.h>
#include <string.h>
#include "ui.h"

void wifi_list(lv_obj_t *p, int x, int y, int w, int h);   // app_settings.c
void city_grid(lv_obj_t *p, int x, int y, int w, int h);

static int s_step;
static lv_obj_t *s_root;
static const char *STEP_NAME[5] = {N_("Welcome"), N_("Country"), N_("City"), N_("Wi-Fi"), N_("Time")};
static void draw(void);

static void go(lv_event_t *e) {
    s_step += (int)(intptr_t)lv_event_get_user_data(e);
    if (s_step < 0) s_step = 0;
    if (s_step > 4) {
        settings_t *s = svc_settings();
        s->setup_done = true;
        svc_settings_save();
        s_step = 0;
        ui_open(&APP_HOME);
        return;
    }
    draw();
}

static void country_pick(lv_event_t *e) {
    int c = (int)(intptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < CITY_N; i++)
        if (CITIES[i].country == c) { apply_city(i); break; }
    svc_settings_save();
    s_step = 2;
    draw();
}

static void time_step(lv_event_t *e) {
    svc_set_time(svc_now() + (int)(intptr_t)lv_event_get_user_data(e));
    draw();
}

static void draw(void) {
    lv_obj_clean(s_root);
    const settings_t *s = svc_settings();
    // progress dots
    for (int i = 0; i < 5; i++) {
        lv_obj_t *d = ui_box(s_root, 40 + i * 150, 34, 140, 6);
        lv_obj_set_style_radius(d, 3, 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(d, lv_color_hex(i <= s_step ? A_HOME : C_LINE), 0);
        ui_text_at(s_root, 40 + i * 150, 48, &font_s, i == s_step ? C_TEXT : C_DIM, STEP_NAME[i]);
    }
    char b[160];
    lv_obj_t *t;
    switch (s_step) {
        case 0:
            ui_icon_at(s_root, 40, 120, &icon_64, A_HOME, IC_HOUSE);
            ui_text_at(s_root, 40, 200, &font_xxl, C_TEXT, "Selamat datang");
            t = ui_text_at(s_root, 44, 280, &font_l, C_MUTED,
                           T("HomeDeck is a home display that runs on its own: prayer times, holidays, clock, Quran and more, without a phone. Four short steps."));
            lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
            lv_obj_set_width(t, 860);
            break;
        case 1:
            ui_text_at(s_root, 40, 90, &font_xl, C_TEXT, T("Where is this display?"));
            ui_text_at(s_root, 42, 140, &font_m, C_MUTED, T("Sets public holidays, the prayer method and the time zone."));
            for (int i = 0; i < 2; i++) {
                bool on = s->country == i;
                lv_obj_t *c = ui_card(s_root, 40 + i * 470, 190, 450, 220);
                lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
                lv_obj_set_style_bg_color(c, on ? ui_mix(C_CARD, A_PRAY, 25) : lv_color_hex(C_CARD), 0);
                if (on) { lv_obj_set_style_border_color(c, lv_color_hex(A_PRAY), 0); lv_obj_set_style_border_width(c, 2, 0); }
                lv_obj_add_event_cb(c, country_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);
                ui_text_at(c, 28, 30, &font_xxl, C_TEXT, COUNTRY[i]);
                ui_text_at(c, 30, 110, &font_m, C_MUTED, i == 0 ? T("JAKIM prayer times  \xC2\xB7  state holidays") : T("Kemenag prayer times  \xC2\xB7  cuti bersama"));
                ui_text_at(c, 30, 140, &font_m, C_MUTED, i == 0 ? "UTC+8" : "WIB / WITA / WIT");
            }
            break;
        case 2:
            snprintf(b, sizeof b, T("Your city in %s"), COUNTRY[s->country]);
            ui_text_at(s_root, 40, 90, &font_xl, C_TEXT, b);
            snprintf(b, sizeof b, T("Chosen: %s  \xC2\xB7  holidays for %s"), s->city, region_name());
            ui_text_at(s_root, 42, 140, &font_m, A_PRAY, b);
            city_grid(s_root, 36, 178, 952, 320);
            break;
        case 3:
            ui_text_at(s_root, 40, 90, &font_xl, C_TEXT, T("Wi-Fi (optional)"));
            ui_text_at(s_root, 42, 140, &font_m, C_MUTED,
                       T("For weather, air quality, Quran streaming and the exact time. Everything else works without it."));
            wifi_list(s_root, 36, 180, 952, 316);
            break;
        default: {
            dt_t n = now_local();
            ui_text_at(s_root, 40, 90, &font_xl, C_TEXT, T("Date and time"));
            ui_text_at(s_root, 42, 140, &font_m, C_MUTED,
                       svc_wifi_state() == WIFI_CONNECTED ? T("Taken from the internet. Check and finish.")
                                                         : T("No internet: set the time with the buttons."));
            snprintf(b, sizeof b, "%02d:%02d", n.h, n.mi);
            ui_text_at(s_root, 40, 176, &font_clock, C_TEXT, b);
            snprintf(b, sizeof b, "%s, %d %s %d", WDAY[n.wday], n.d, MONTH[n.m - 1], n.y);
            ui_text_at(s_root, 48, 340, &font_l, C_TEXT, b);
            static const struct { const char *t; int s; } STEP[6] = {{N_("-1 day"), -86400}, {N_("+1 day"), 86400}, {N_("-1 h"), -3600},
                                                                     {N_("+1 h"), 3600}, {N_("-1 min"), -60}, {N_("+1 min"), 60}};
            for (int i = 0; i < 6; i++) ui_button(s_root, 40 + i * 156, 390, 146, 56, NULL, STEP[i].t, A_HOME, time_step, (void *)(intptr_t)STEP[i].s);
            break;
        }
    }
    if (s_step > 0) ui_button(s_root, 40, 516, 160, 60, IC_CHEVRON_LEFT, T("Back"), C_MUTED, go, (void *)(intptr_t)-1);
    if (s_step == 3) ui_button(s_root, 640, 516, 160, 60, NULL, T("Skip"), C_MUTED, go, (void *)(intptr_t)1);
    if (s_step != 1) ui_button(s_root, 824, 516, 160, 60, s_step == 4 ? IC_CHECK : IC_CHEVRON_RIGHT, s_step == 4 ? T("Done") : T("Next"), A_HOME,
                               go, (void *)(intptr_t)1);
}

static void build(lv_obj_t *body) {
    s_root = body;
    draw();
}

static void tick(void) {   // the time step shows a running clock; the Wi-Fi list refreshes
    static uint32_t t;
    if ((s_step == 4 || s_step == 3) && lv_tick_get() - t > (s_step == 4 ? 1000u : 4000u) && !lv_obj_get_child_count(lv_layer_top())) {
        t = lv_tick_get();
        draw();
    }
}

void setup_show_step(int step) { s_step = step; if (ui_current() == &APP_SETUP) draw(); }

const app_t APP_SETUP = {"setup", N_("Setup"), IC_SETTINGS, N_("First start: country, city, Wi-Fi, time"), A_HOME, build, tick, true, false};
