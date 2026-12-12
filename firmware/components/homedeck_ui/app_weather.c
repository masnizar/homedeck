// Weather — now, next 24 hours (temperature line + rain chance bars) and 7 days. Open-Meteo data.
#include <stdio.h>
#include "ui.h"

static void now_card(lv_obj_t *p, const weather_t *w) {
    lv_obj_t *c = ui_card(p, 24, 8, 380, 250);
    dt_t t = now_local();
    int nm = t.h * 60 + t.mi;
    bool night = nm < w->sunrise_min || nm > w->sunset_min;
    ui_icon_at(c, 20, 24, &icon_64, A_WX, wmo_icon(w->code, night));
    char b[64];
    snprintf(b, sizeof b, "%.0f\xC2\xB0", w->temp);
    ui_text_at(c, 104, 8, &font_xxl, C_TEXT, b);
    lv_obj_t *cond = ui_text_at(c, 226, 22, &font_m, C_TEXT, wmo_text(w->code));
    lv_label_set_long_mode(cond, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(cond, 140);
    snprintf(b, sizeof b, T("Feels like %.0f\xC2\xB0"), w->feels);
    ui_text_at(c, 226, 50, &font_s, C_MUTED, b);
    struct { const char *ic, *lbl; char v[24]; } it[4] = {
        {IC_DROPLETS, N_("Humidity")}, {IC_WIND, N_("Wind")}, {IC_SUN, N_("UV index")}, {IC_SUNSET, N_("Sun")}};
    snprintf(it[0].v, 24, "%d%%", w->humidity);
    snprintf(it[1].v, 24, "%.0f km/h", w->wind_kmh);
    snprintf(it[2].v, 24, "%.0f %s", w->uv, w->uv >= 8 ? T("very high") : w->uv >= 6 ? T("high") : T("moderate"));
    char a[12], z[12];
    fmt_hm(a, w->sunrise_min, true);
    fmt_hm(z, w->sunset_min, true);
    snprintf(it[3].v, 24, "%s - %s", a, z);
    for (int i = 0; i < 4; i++) {
        int x = 20 + (i % 2) * 180, y = 110 + (i / 2) * 66;
        ui_icon_at(c, x, y + 6, &icon_22, A_WX, it[i].ic);
        ui_text_at(c, x + 32, y, &font_s, C_MUTED, it[i].lbl);
        ui_text_at(c, x + 32, y + 20, &font_m, C_TEXT, it[i].v);
    }
}

static void hours(lv_obj_t *p, const weather_t *w) {
    lv_obj_t *c = ui_card(p, 24, 274, 380, 246);
    ui_text_at(c, 20, 14, &font_m, C_TEXT, T("Next 24 hours"));
    ui_text_at(c, 270, 18, &font_s, A_WX, T("\xE2\x80\xA2 rain %"));
    lv_obj_t *ch = lv_chart_create(c);
    lv_obj_set_pos(ch, 12, 50);
    lv_obj_set_size(ch, 356, 150);
    lv_obj_set_style_bg_opa(ch, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ch, 0, 0);
    lv_obj_set_style_pad_all(ch, 6, 0);
    lv_chart_set_div_line_count(ch, 4, 0);
    lv_obj_set_style_line_color(ch, lv_color_hex(0x232A36), LV_PART_MAIN);
    lv_chart_set_point_count(ch, 24);
    lv_chart_set_type(ch, LV_CHART_TYPE_BAR);
    lv_chart_set_axis_range(ch, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_series_t *rain = lv_chart_add_series(ch, ui_mix(C_CARD, A_WX, 45), LV_CHART_AXIS_PRIMARY_Y);
    for (int i = 0; i < 24; i++) lv_chart_set_next_value(ch, rain, w->hourly_rain[i]);
    lv_obj_set_style_pad_column(ch, 2, 0);
    // temperature as a line on top
    float lo = 99, hi = -99;
    for (int i = 0; i < 24; i++) {
        if (w->hourly_temp[i] < lo) lo = w->hourly_temp[i];
        if (w->hourly_temp[i] > hi) hi = w->hourly_temp[i];
    }
    ui_sparkline(c, 20, 56, 340, 120, w->hourly_temp, 24, A_CLOCK);
    char b[32];
    snprintf(b, sizeof b, "%.0f\xC2\xB0 / %.0f\xC2\xB0", hi, lo);
    ui_text_at(c, 170, 18, &font_s, A_CLOCK, b);
    dt_t t = now_local();
    for (int i = 0; i < 4; i++) {
        snprintf(b, sizeof b, "%02d:00", (t.h + i * 6) % 24);
        ui_text_at(c, 14 + i * 87, 206, &font_s, C_DIM, b);
    }
}

static void days(lv_obj_t *p, const weather_t *w) {
    lv_obj_t *c = ui_card(p, 420, 8, 492, 512);
    ui_text_at(c, 20, 14, &font_m, C_TEXT, T("7 days"));
    dt_t t = now_local();
    float lo = 99, hi = -99;
    for (int i = 0; i < 7; i++) {
        if (w->day_lo[i] < lo) lo = w->day_lo[i];
        if (w->day_hi[i] > hi) hi = w->day_hi[i];
    }
    for (int i = 0; i < 7; i++) {
        int y = 54 + i * 64;
        char b[32];
        int wd = (t.wday + i) % 7;
        ui_text_at(c, 20, y + 14, &font_m, i == 0 ? A_WX : C_TEXT, i == 0 ? T("Today") : WDAY3[wd]);
        ui_icon_at(c, 100, y + 8, &icon_32, C_TEXT, wmo_icon(w->day_code[i], false));
        snprintf(b, sizeof b, "%d%%", w->day_rain[i]);
        ui_text_at(c, 146, y + 16, &font_s, w->day_rain[i] >= 50 ? A_WX : C_DIM, b);
        snprintf(b, sizeof b, "%.0f\xC2\xB0", w->day_lo[i]);
        ui_text_at(c, 200, y + 14, &font_m, C_MUTED, b);
        // range bar
        int x0 = 250, span = 170;
        lv_obj_t *tr = ui_box(c, x0, y + 24, span, 8);
        lv_obj_set_style_bg_color(tr, lv_color_hex(C_LINE), 0);
        lv_obj_set_style_bg_opa(tr, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(tr, 4, 0);
        int a = (int)((w->day_lo[i] - lo) / (hi - lo + 0.01f) * span);
        int z = (int)((w->day_hi[i] - lo) / (hi - lo + 0.01f) * span);
        lv_obj_t *r = ui_box(tr, a, 0, z - a < 10 ? 10 : z - a, 8);
        lv_obj_set_style_bg_color(r, lv_color_hex(A_CLOCK), 0);
        lv_obj_set_style_bg_grad_color(r, lv_color_hex(0xFF7A66), 0);
        lv_obj_set_style_bg_grad_dir(r, LV_GRAD_DIR_HOR, 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(r, 4, 0);
        snprintf(b, sizeof b, "%.0f\xC2\xB0", w->day_hi[i]);
        ui_text_at(c, 432, y + 14, &font_m, C_TEXT, b);
    }
}

static void build(lv_obj_t *body) {
    const weather_t *w = svc_weather();
    if (!w->valid) {
        ui_text_at(body, 40, 40, &font_l, C_MUTED, T("No weather yet: check Wi-Fi in Settings."));
        return;
    }
    now_card(body, w);
    hours(body, w);
    days(body, w);
}

const app_t APP_WX = {"weather", N_("Weather"), IC_CLOUD_SUN, N_("Now, 24 hours and 7 days from Open-Meteo (no key needed)"),
                      A_WX, build, NULL, false, true};
