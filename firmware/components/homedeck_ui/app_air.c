// Air quality and haze — US AQI and particles from Open-Meteo's air-quality model (no key), next 24 hours,
// next days, what to do. A chime + banner when it crosses the alert level (Settings > Family + alerts).
// Note: Malaysia's API (APIMS) and Indonesia's ISPU use their own formulas; the local words shown are the
// nearest category, the number is the US EPA scale.
#include <stdio.h>
#include <string.h>
#include "ui.h"

static const int AQ_LIMIT[6] = {50, 100, 150, 200, 300, 9999};
static const uint32_t AQ_COLOR[6] = {0x3DD68C, 0xF5D33B, 0xFB923C, 0xFF5D5D, 0xA78BFA, 0xB91C4B};
static const char *AQ_EN[6] = {N_("Good"), N_("Moderate"), N_("Unhealthy for sensitive groups"), N_("Unhealthy"), N_("Very unhealthy"), N_("Hazardous")};
static const char *AQ_MY[6] = {"Baik", "Sederhana", "Tidak sihat (sensitif)", "Tidak sihat", "Sangat tidak sihat", "Berbahaya"};
static const char *AQ_ID[6] = {"Baik", "Sedang", "Tidak sehat (sensitif)", "Tidak sehat", "Sangat tidak sehat", "Berbahaya"};
static const char *AQ_DO[6] = {
    N_("Clean air. A good time to open the windows."),
    N_("Fine for most people. Sensitive people: go easy on long outdoor exercise."),
    N_("Children, the elderly and people with asthma: keep outdoor time short."),
    N_("Close the windows, run the air purifier, wear a mask outside."),
    N_("Stay indoors with windows shut. Avoid all outdoor exercise."),
    N_("Stay indoors. Follow the official advice."),
};

static int level(int aqi) {
    int i = 0;
    while (i < 5 && aqi > AQ_LIMIT[i]) i++;
    return i;
}
const char *aqi_label(int aqi) { return AQ_EN[level(aqi)]; }
uint32_t aqi_color(int aqi) { return AQ_COLOR[level(aqi)]; }

static lv_obj_t *s_big, *s_cat, *s_local, *s_do, *s_ring, *s_val[4], *s_bar[4], *s_upd;
static lv_obj_t *s_col[24], *s_hr[24], *s_day[4], *s_daylbl[4];

static void build(lv_obj_t *body) {
    lv_obj_t *c = ui_card(body, 24, 8, 452, 300);
    s_ring = lv_arc_create(c);
    lv_obj_set_size(s_ring, 176, 176);
    lv_obj_set_pos(s_ring, 20, 24);
    lv_arc_set_rotation(s_ring, 135);
    lv_arc_set_bg_angles(s_ring, 0, 270);
    lv_arc_set_range(s_ring, 0, 300);
    lv_obj_remove_style(s_ring, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(s_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_ring, 14, 0);
    lv_obj_set_style_arc_width(s_ring, 14, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(C_LINE), 0);
    s_big = ui_label(c, &font_xxl, C_TEXT, "");
    lv_obj_align_to(s_big, s_ring, LV_ALIGN_CENTER, 0, -6);
    lv_obj_t *u = ui_label(c, &font_s, C_MUTED, "US AQI");
    lv_obj_align_to(u, s_ring, LV_ALIGN_CENTER, 0, 34);
    s_cat = ui_text_at(c, 216, 40, &font_l, C_TEXT, "");
    lv_label_set_long_mode(s_cat, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(s_cat, 216);
    s_local = ui_text_at(c, 216, 112, &font_m, C_MUTED, "");
    s_do = ui_text_at(c, 216, 146, &font_s, C_TEXT, "");
    lv_label_set_long_mode(s_do, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(s_do, 216);
    s_upd = ui_text_at(c, 20, 262, &font_s, C_DIM, "");

    lv_obj_t *p = ui_card(body, 488, 8, 424, 300);
    ui_text_at(p, 20, 16, &font_s, C_MUTED, T("PARTICLES AND GASES (\xC2\xB5g/m\xC2\xB3)"));
    static const char *names[4] = {"PM2.5", "PM10", N_("Ozone"), "NO2"};
    for (int i = 0; i < 4; i++) {
        int y = 54 + i * 60;
        ui_text_at(p, 20, y, &font_m, C_TEXT, names[i]);
        s_val[i] = ui_text_at(p, 120, y, &font_m, C_TEXT, "");
        lv_obj_t *track = ui_box(p, 200, y + 9, 200, 10);
        lv_obj_set_style_radius(track, 5, 0);
        lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(track, lv_color_hex(C_LINE), 0);
        s_bar[i] = ui_box(track, 0, 0, 10, 10);
        lv_obj_set_style_radius(s_bar[i], 5, 0);
        lv_obj_set_style_bg_opa(s_bar[i], LV_OPA_COVER, 0);
    }

    lv_obj_t *h = ui_card(body, 24, 320, 888, ui_body_h() - 328);
    ui_text_at(h, 20, 14, &font_s, C_MUTED, T("NEXT 24 HOURS"));
    int ch = ui_body_h() - 328 - 90;
    for (int i = 0; i < 24; i++) {
        s_col[i] = ui_box(h, 20 + i * 24, 40, 16, 10);
        lv_obj_set_style_radius(s_col[i], 4, 0);
        lv_obj_set_style_bg_opa(s_col[i], LV_OPA_COVER, 0);
        s_hr[i] = ui_text_at(h, 18 + i * 24, 44 + ch, &font_s, C_DIM, "");
    }
    lv_obj_t *sep = ui_box(h, 608, 14, 1, ch + 50);
    lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(sep, lv_color_hex(C_LINE), 0);
    ui_text_at(h, 630, 14, &font_s, C_MUTED, T("DAYS (HIGHEST)"));
    for (int i = 0; i < 4; i++) {
        s_daylbl[i] = ui_text_at(h, 630 + i * 62, 46, &font_s, C_MUTED, "");
        s_day[i] = ui_label(h, &font_l, C_TEXT, "");
        lv_obj_set_pos(s_day[i], 630 + i * 62, 72);
    }
}

static void tick(void) {
    const air_t *a = svc_air();
    if (!a->valid) {
        ui_set_text(s_big, "--");
        ui_set_text(s_cat, T("Waiting for data"));
        ui_set_text(s_do, T("Needs the internet: Open-Meteo air-quality forecast for your city."));
        return;
    }
    int lv = level(a->aqi);
    char b[64];
    snprintf(b, sizeof b, "%d", a->aqi);
    ui_set_text(s_big, b);
    lv_obj_align_to(s_big, s_ring, LV_ALIGN_CENTER, 0, -6);
    lv_arc_set_value(s_ring, a->aqi > 300 ? 300 : a->aqi);
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(AQ_COLOR[lv]), LV_PART_INDICATOR);
    ui_set_text(s_cat, T(AQ_EN[lv]));
    lv_obj_set_style_text_color(s_cat, lv_color_hex(AQ_COLOR[lv]), 0);
    const settings_t *st = svc_settings();
    snprintf(b, sizeof b, "%s: %s", st->country == COUNTRY_MY ? "API" : "ISPU", (st->country == COUNTRY_MY ? AQ_MY : AQ_ID)[lv]);
    ui_set_text(s_local, b);
    lv_obj_update_layout(s_cat);
    lv_obj_set_y(s_local, 40 + lv_obj_get_height(s_cat) + 6);
    lv_obj_set_y(s_do, 40 + lv_obj_get_height(s_cat) + 40);
    ui_set_text(s_do, T(AQ_DO[lv]));
    dt_t t;
    dt_local(a->updated, st->tz_min, &t);
    char hm[16];
    fmt_hm(hm, t.h * 60 + t.mi, st->h24);
    snprintf(b, sizeof b, T("%s  \xC2\xB7  Open-Meteo, updated %s"), st->city, hm);
    ui_set_text(s_upd, b);
    // pollutants: bar against the WHO 24 h guideline x 4 (PM2.5 15, PM10 45, O3 100, NO2 25)
    const float v[4] = {a->pm25, a->pm10, a->o3, a->no2}, scale[4] = {60, 180, 240, 100};
    for (int i = 0; i < 4; i++) {
        snprintf(b, sizeof b, "%.0f", v[i]);
        ui_set_text(s_val[i], b);
        int w = (int)(v[i] / scale[i] * 200);
        lv_obj_set_width(s_bar[i], w < 10 ? 10 : w > 200 ? 200 : w);
        float r = v[i] / scale[i];
        lv_obj_set_style_bg_color(s_bar[i], lv_color_hex(r < 0.25f ? AQ_COLOR[0] : r < 0.5f ? AQ_COLOR[1] : r < 0.75f ? AQ_COLOR[2] : AQ_COLOR[3]), 0);
    }
    // 24 h columns
    int ch = ui_body_h() - 328 - 90, top = 1;
    for (int i = 0; i < 24; i++) if (a->hourly_aqi[i] > top) top = a->hourly_aqi[i];
    if (top < 150) top = 150;
    dt_t now = now_local();
    for (int i = 0; i < 24; i++) {
        int hgt = a->hourly_aqi[i] * ch / top;
        if (hgt < 4) hgt = 4;
        lv_obj_set_size(s_col[i], 16, hgt);
        lv_obj_set_y(s_col[i], 40 + ch - hgt);
        lv_obj_set_style_bg_color(s_col[i], lv_color_hex(aqi_color(a->hourly_aqi[i])), 0);
        if (i % 4 == 0) {
            snprintf(b, sizeof b, "%02d", (now.h + i) % 24);
            ui_set_text(s_hr[i], b);
        }
    }
    for (int i = 0; i < 4; i++) {
        int64_t z = days_from_civil(now.y, now.m, now.d) + i;
        int yy, mm, dd;
        civil_from_days(z, &yy, &mm, &dd);
        ui_set_text(s_daylbl[i], i == 0 ? T("Today") : WDAY3[weekday(yy, mm, dd)]);
        snprintf(b, sizeof b, "%d", a->day_max_aqi[i]);
        ui_set_text(s_day[i], b);
        lv_obj_set_style_text_color(s_day[i], lv_color_hex(aqi_color(a->day_max_aqi[i])), 0);
    }
}

const app_t APP_AIR = {"air", N_("Air quality"), IC_WIND, N_("Haze and air quality: US AQI, PM2.5, next 24 hours, alert"),
                       A_AIR, build, tick, false, false};
