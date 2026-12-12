// Today — the dashboard: clock, Gregorian + Hijri date, next prayer, weather, agenda, prayer strip.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

static lv_obj_t *l_time, *l_sec, *l_ampm, *l_date, *l_hijri, *l_np_name, *l_np_cd, *l_np_at;
static lv_obj_t *cell[PR_N], *cell_name[PR_N], *cell_time[PR_N];
static lv_obj_t *np_arc;
static int s_day = -1;

static void open_cal(lv_event_t *e) { (void)e; ui_open(&APP_CAL); }

// Coming up: the next public holidays of the chosen country / state, with days to go
static void coming_up(lv_obj_t *body) {
    lv_obj_t *c = ui_card(body, 24, 262, 500, 218);
    ui_icon_at(c, 18, 16, &icon_22, A_CAL, IC_CALENDAR_DAYS);
    ui_text_at(c, 50, 14, &font_m, C_TEXT, school_count() ? T("Holidays") : T("Public holidays"));
    lv_obj_t *more = ui_text_at(c, 0, 16, &font_s, C_MUTED, region_name());
    lv_obj_align(more, LV_ALIGN_TOP_RIGHT, -18, 16);
    dt_t t = now_local();
    int64_t today = days_from_civil(t.y, t.m, t.d);
    holiday_t h[8];
    int n = holidays_next(t.y, t.m, t.d, 366, h, 8), row = 0;
    sbreak_t sb;
    int ns = school_count();
    for (int k = 0; k < ns && row < 3; k++) {   // each school's holiday on now, or its next one
        int sl = school_next(k, t.y, t.m, t.d, &sb);
        if (sl > 120) continue;
        int y = 52 + row * 40;
        uint32_t col = school_color(k);
        lv_obj_t *bar = ui_box(c, 18, y + 4, 5, 30);
        lv_obj_set_style_bg_color(bar, lv_color_hex(col), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar, 3, 0);
        char when[40], d[24], nm[64];
        if (sl < 0) {   // nothing known after today: the school has not published its next calendar yet
            ui_text_at(c, 36, y + 6, &font_m, col, school_short(k));
            ui_text_at(c, 170, y + 6, &font_m, C_MUTED, T("Next calendar not out yet"));
            row++;
            continue;
        }
        if (sl == 0) snprintf(when, sizeof when, T("until %d %s"), (int)(sb.to % 100), MONTH3[sb.to / 100 % 100 - 1]);
        else snprintf(when, sizeof when, "%s %d %s", WDAY3[weekday(sb.from / 10000, sb.from / 100 % 100, sb.from % 100)],
                      (int)(sb.from % 100), MONTH3[sb.from / 100 % 100 - 1]);
        ui_text_at(c, 36, y + 6, &font_m, col, when);
        if (ns > 1) snprintf(nm, sizeof nm, "%s  \xC2\xB7  %s", school_short(k), sb.name);
        else snprintf(nm, sizeof nm, "%s", sb.name);
        lv_obj_t *ti = ui_text_at(c, 170, y + 6, &font_m, C_TEXT, nm);
        lv_label_set_long_mode(ti, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(ti, 236, 24);
        if (sl == 0) {
            int left = school_days_left(&sb, t.y, t.m, t.d);
            snprintf(d, sizeof d, left == 0 ? T("last day") : T("%d days left"), left);
        } else snprintf(d, sizeof d, sl == 1 ? T("tomorrow") : T("in %d days"), sl);
        lv_obj_t *l = ui_label(c, &font_s, col, d);
        lv_obj_align(l, LV_ALIGN_TOP_RIGHT, -18, y + 9);
        row++;
    }
    for (int i = 0; i < n && row < 4; i++) {
        if (i && h[i].y == h[i - 1].y && h[i].m == h[i - 1].m && h[i].d == h[i - 1].d) continue;
        int y = 52 + row * 40;
        bool joint = h[i].flags & HOL_JOINT;
        lv_obj_t *bar = ui_box(c, 18, y + 4, 5, 30);
        lv_obj_set_style_bg_color(bar, lv_color_hex(joint ? A_CLOCK : A_CAL), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar, 3, 0);
        int left = (int)(days_from_civil(h[i].y, h[i].m, h[i].d) - today);
        char when[32];
        snprintf(when, sizeof when, "%s %d %s", WDAY3[weekday(h[i].y, h[i].m, h[i].d)], h[i].d, MONTH3[h[i].m - 1]);
        ui_text_at(c, 36, y + 6, &font_m, C_MUTED, when);
        lv_obj_t *ti = ui_text_at(c, 170, y + 6, &font_m, C_TEXT, h[i].name);
        lv_label_set_long_mode(ti, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(ti, 236, 24);
        char d[16];
        snprintf(d, sizeof d, left == 0 ? T("today") : left == 1 ? T("tomorrow") : T("%d days"), left);
        lv_obj_t *l = ui_label(c, &font_s, left <= 7 ? A_CAL : C_DIM, d);
        lv_obj_align(l, LV_ALIGN_TOP_RIGHT, -18, y + 9);
        row++;
    }
    if (!row) ui_text_at(c, 36, 70, &font_m, C_MUTED, T("No holidays in the next 12 months."));
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, open_cal, LV_EVENT_CLICKED, NULL);
}
static void open_pray(lv_event_t *e) { (void)e; ui_open(&APP_PRAY); }
static void open_wx(lv_event_t *e) { (void)e; ui_open(&APP_WX); }
static void open_air(lv_event_t *e) { lv_event_stop_bubbling(e); ui_open(&APP_AIR); }

static void weather(lv_obj_t *body) {
    const weather_t *w = svc_weather();
    lv_obj_t *c = ui_card(body, 548, 230, 364, 250);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, open_wx, LV_EVENT_CLICKED, NULL);
    ui_icon_at(c, 18, 16, &icon_22, A_WX, IC_MAP_PIN);
    ui_text_at(c, 46, 14, &font_m, C_TEXT, svc_settings()->city);
    const air_t *a = svc_air();   // air quality in the corner: tap opens the Air quality app
    if (a->valid) {
        char q[32];
        snprintf(q, sizeof q, "AQI %d", a->aqi);
        lv_obj_t *p = ui_pill(c, 0, 0, q, aqi_color(a->aqi), aqi_color(a->aqi));
        lv_obj_align(p, LV_ALIGN_TOP_RIGHT, -14, 12);
        lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(p, 10);
        lv_obj_add_event_cb(p, open_air, LV_EVENT_CLICKED, NULL);
    }
    if (!w->valid) {
        ui_text_at(c, 18, 110, &font_m, C_MUTED, T("Waiting for weather..."));
        return;
    }
    dt_t t = now_local();
    int nowm = t.h * 60 + t.mi;
    bool night = nowm < w->sunrise_min || nowm > w->sunset_min;
    ui_icon_at(c, 18, 56, &icon_64, A_WX, wmo_icon(w->code, night));
    char b[64];
    snprintf(b, sizeof b, "%.0f\xC2\xB0", w->temp);
    ui_text_at(c, 104, 46, &font_xxl, C_TEXT, b);
    snprintf(b, sizeof b, "%s", wmo_text(w->code));
    ui_text_at(c, 220, 56, &font_m, C_TEXT, b);
    snprintf(b, sizeof b, T("Feels %.0f\xC2\xB0"), w->feels);
    ui_text_at(c, 220, 82, &font_s, C_MUTED, b);
    // next hours
    for (int i = 0; i < 4; i++) {
        int h = (t.h + 1 + i * 2) % 24;
        int x = 18 + i * 84;
        snprintf(b, sizeof b, "%02d:00", h);
        ui_text_at(c, x, 140, &font_s, C_MUTED, b);
        ui_icon_at(c, x + 6, 164, &icon_32, C_TEXT, wmo_icon(w->hourly_code[1 + i * 2], h < 7 || h > 19));
        snprintf(b, sizeof b, "%.0f\xC2\xB0  %d%%", w->hourly_temp[1 + i * 2], w->hourly_rain[1 + i * 2]);
        lv_obj_t *l = ui_text_at(c, x, 204, &font_s, w->hourly_rain[1 + i * 2] >= 50 ? A_WX : C_TEXT, b);
        (void)l;
    }
}

static void prayer_card(lv_obj_t *body) {
    lv_obj_t *c = ui_card(body, 548, 24, 364, 190);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c, open_pray, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(c, ui_mix(C_CARD, A_PRAY, 10), 0);
    np_arc = lv_arc_create(c);
    lv_obj_set_size(np_arc, 132, 132);
    lv_obj_set_pos(np_arc, 16, 28);
    lv_arc_set_rotation(np_arc, 270);
    lv_arc_set_bg_angles(np_arc, 0, 360);
    lv_arc_set_range(np_arc, 0, 1000);
    lv_obj_remove_style(np_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(np_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(np_arc, 10, 0);
    lv_obj_set_style_arc_width(np_arc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(np_arc, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_arc_color(np_arc, lv_color_hex(A_PRAY), LV_PART_INDICATOR);
    lv_obj_t *ic = ui_label(c, &icon_48, A_PRAY, IC_MOSQUE);
    lv_obj_align_to(ic, np_arc, LV_ALIGN_CENTER, 0, 0);
    ui_text_at(c, 168, 22, &font_s, C_MUTED, T("NEXT PRAYER"));
    l_np_name = ui_text_at(c, 168, 42, &font_xl, C_TEXT, "");
    l_np_cd = ui_text_at(c, 168, 88, &font_xl, A_PRAY, "");
    l_np_at = ui_text_at(c, 168, 134, &font_m, C_MUTED, "");
}

static void strip(lv_obj_t *body) {
    lv_obj_t *c = ui_box(body, 24, 496, 888, 84);
    int w = 888 / PR_N;
    for (int i = 0; i < PR_N; i++) {
        lv_obj_t *k = ui_box(c, i * w + (i ? 4 : 0), 0, w - 4, 84);
        lv_obj_set_style_bg_color(k, lv_color_hex(C_CARD), 0);
        lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(k, 16, 0);
        lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(k, open_pray, LV_EVENT_CLICKED, NULL);
        cell_name[i] = ui_label(k, &font_m, C_MUTED, PRAYER[i]);
        lv_obj_align(cell_name[i], LV_ALIGN_TOP_MID, 0, 10);
        cell_time[i] = ui_label(k, &font_l, C_TEXT, "");
        lv_obj_align(cell_time[i], LV_ALIGN_BOTTOM_MID, 0, -10);
        cell[i] = k;
    }
}

static void build(lv_obj_t *body) {
    s_day = -1;
    l_time = ui_text_at(body, 18, 16, &font_clock, C_TEXT, "");
    l_sec = ui_text_at(body, 0, 0, &font_xl, C_MUTED, "");
    l_ampm = ui_text_at(body, 0, 0, &font_l, C_MUTED, "");
    l_date = ui_text_at(body, 28, 172, &font_xl, C_TEXT, "");
    l_hijri = ui_text_at(body, 28, 216, &font_l, A_PRAY, "");
    lv_obj_t *cal_hit = ui_box(body, 24, 160, 500, 96);
    lv_obj_add_flag(cal_hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cal_hit, open_cal, LV_EVENT_CLICKED, NULL);
    prayer_card(body);
    weather(body);
    coming_up(body);
    strip(body);
}

static void tick(void) {
    const settings_t *st = svc_settings();
    dt_t n = now_local();
    char b[64];
    int h = st->h24 ? n.h : (n.h % 12 ? n.h % 12 : 12);
    snprintf(b, sizeof b, st->h24 ? "%02d:%02d" : "%d:%02d", h, n.mi);
    ui_set_text(l_time, b);
    snprintf(b, sizeof b, "%02d", n.s);
    ui_set_text(l_sec, b);
    lv_obj_update_layout(l_time);
    lv_obj_set_pos(l_sec, lv_obj_get_x(l_time) + lv_obj_get_width(l_time) + 10, 116);
    ui_set_text(l_ampm, st->h24 ? "" : (n.h < 12 ? "AM" : "PM"));
    lv_obj_set_pos(l_ampm, lv_obj_get_x(l_time) + lv_obj_get_width(l_time) + 12, 64);

    if (n.d != s_day) {
        s_day = n.d;
        snprintf(b, sizeof b, "%s, %d %s %d", WDAY[n.wday], n.d, MONTH[n.m - 1], n.y);
        ui_set_text(l_date, b);
        hijri_t hj = hijri_from_civil(n.y, n.m, n.d, st->hijri_adj);
        snprintf(b, sizeof b, "%d %s %d H", hj.d, HMONTH[hj.m - 1], hj.y);
        ui_set_text(l_hijri, b);
    }
    int t[PR_N];
    prayer_times(n.y, n.m, n.d, t);
    next_prayer_t np = next_prayer();
    int cur = current_prayer(t, n.h * 60 + n.mi);
    for (int i = 0; i < PR_N; i++) {
        fmt_hm(b, t[i], st->h24);
        ui_set_text(cell_time[i], b);
        bool is_next = i == np.idx && !np.tomorrow;
        bool is_cur = i == cur;
        lv_obj_set_style_bg_color(cell[i], is_next ? lv_color_hex(A_PRAY) : is_cur ? ui_mix(C_CARD, A_PRAY, 18) : lv_color_hex(C_CARD), 0);
        lv_obj_set_style_text_color(cell_name[i], lv_color_hex(is_next ? 0x06281C : C_MUTED), 0);
        lv_obj_set_style_text_color(cell_time[i], lv_color_hex(is_next ? 0x06281C : C_TEXT), 0);
    }
    ui_set_text(l_np_name, PRAYER[np.idx]);
    fmt_countdown(b, np.secs_left);
    char at[24], line[48];
    ui_set_text(l_np_cd, b);
    fmt_hm(at, np.at_min, st->h24);
    snprintf(line, sizeof line, np.tomorrow ? T("Tomorrow %s") : T("at %s"), at);
    ui_set_text(l_np_at, line);
    // arc: share of the gap between the previous prayer and the next one that has passed
    int prev = cur >= 0 ? t[cur] : t[PR_ISHA] - 1440;
    int gap = (np.tomorrow ? 1440 + np.at_min : np.at_min) - prev;
    int left = (int)(np.secs_left / 60);
    int pm = gap > 0 ? 1000 - left * 1000 / gap : 0;
    lv_arc_set_value(np_arc, pm < 0 ? 0 : pm > 1000 ? 1000 : pm);
}

const app_t APP_HOME = {"home", N_("Today"), IC_HOUSE, N_("Clock, dates, next prayer, weather, air and the next holidays at a glance"),
                        A_HOME, build, tick, false, true};
