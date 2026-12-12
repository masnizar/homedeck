// Calendar — month grid with Hijri dates and the public holidays of the chosen country and state.
// Weekends follow the state (Kedah, Kelantan, Terengganu: Friday + Saturday). Day details and the
// holidays coming up on the right. Works offline: the holidays are built in (holidays_data.c).
#include <stdio.h>
#include <string.h>
#include "ui.h"

static int vy, vm, sel_d;           // month on view, selected day
static lv_obj_t *s_root;

static void rebuild(void);

static void nav(lv_event_t *e) {
    int step = (int)(intptr_t)lv_event_get_user_data(e);
    if (step == 0) {
        dt_t t = now_local();
        vy = t.y; vm = t.m; sel_d = t.d;
    } else {
        vm += step;
        if (vm < 1) { vm = 12; vy--; }
        if (vm > 12) { vm = 1; vy++; }
        sel_d = 1;
    }
    rebuild();
}

static void pick(lv_event_t *e) {
    sel_d = (int)(intptr_t)lv_event_get_user_data(e);
    rebuild();
}

static void open_settings(lv_event_t *e) { (void)e; settings_open_section(1); }

const char *region_name(void) {
    const settings_t *s = svc_settings();
    static char b[48];
    if (s->country == COUNTRY_MY && s->state >= 0) snprintf(b, sizeof b, "%s, %s", COUNTRY[0], MY_STATE[s->state]);
    else snprintf(b, sizeof b, "%s", COUNTRY[s->country]);
    return b;
}

static void grid(lv_obj_t *p) {
    const settings_t *st = svc_settings();
    dt_t now = now_local();
    char b[64];
    snprintf(b, sizeof b, "%s %d", MONTH[vm - 1], vy);
    ui_text_at(p, 24, 0, &font_xl, C_TEXT, b);
    hijri_t h1 = hijri_from_civil(vy, vm, 1, st->hijri_adj);
    hijri_t h2 = hijri_from_civil(vy, vm, days_in_month(vy, vm), st->hijri_adj);
    if (h1.m == h2.m) snprintf(b, sizeof b, "%s %d H", HMONTH[h1.m - 1], h1.y);
    else snprintf(b, sizeof b, "%s - %s %d H", HMONTH[h1.m - 1], HMONTH[h2.m - 1], h2.y);
    ui_text_at(p, 26, 44, &font_m, A_PRAY, b);
    // which holidays: tap to change the country / state
    lv_obj_t *rg = ui_pill(p, 0, 0, region_name(), A_CAL, C_TEXT);
    lv_obj_set_pos(rg, 26, 72);
    lv_obj_add_flag(rg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(rg, 8);
    lv_obj_add_event_cb(rg, open_settings, LV_EVENT_CLICKED, NULL);
    ui_button(p, 404, 8, 56, 48, IC_CHEVRON_LEFT, NULL, A_CAL, nav, (void *)(intptr_t)-1);
    ui_button(p, 468, 8, 80, 48, NULL, T("Today"), A_CAL, nav, (void *)(intptr_t)0);
    ui_button(p, 556, 8, 56, 48, IC_CHEVRON_RIGHT, NULL, A_CAL, nav, (void *)(intptr_t)1);

    const int cw = 84, ch = 56, gx = 24, gy = 136;
    // weekend columns for the header: test a week whose Monday is known (2026-12-14)
    for (int i = 0; i < 7; i++) {
        lv_obj_t *l = ui_label(p, &font_s, is_weekend(2026, 12, 14 + i) ? A_CAL : C_MUTED, WDAY3[(i + 1) % 7]);   // Monday first
        lv_obj_set_pos(l, gx + i * (cw + 4) + 8, gy - 24);
    }
    int first = (weekday(vy, vm, 1) + 6) % 7;  // Monday first
    int dim = days_in_month(vy, vm);
    for (int d = 1; d <= dim; d++) {
        int idx = first + d - 1, col = idx % 7, row = idx / 7;
        lv_obj_t *c = ui_box(p, gx + col * (cw + 4), gy + row * (ch + 4), cw, ch);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, pick, LV_EVENT_CLICKED, (void *)(intptr_t)d);
        lv_obj_set_style_radius(c, 12, 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        holiday_t hol[3];
        int nh = holidays_on(vy, vm, d, hol, 3);
        bool joint = nh && (hol[0].flags & HOL_JOINT);
        bool today = vy == now.y && vm == now.m && d == now.d;
        bool sel = d == sel_d;
        lv_obj_set_style_bg_color(c, sel ? lv_color_hex(A_CAL) : nh ? ui_mix(C_CARD, joint ? A_CLOCK : A_CAL, 18)
                                                               : lv_color_hex(C_CARD), 0);
        if (today && !sel) {
            lv_obj_set_style_border_color(c, lv_color_hex(A_CAL), 0);
            lv_obj_set_style_border_width(c, 2, 0);
        }
        uint32_t fg = sel ? 0x2A0B06 : nh ? (joint ? A_CLOCK : A_CAL) : is_weekend(vy, vm, d) ? A_CAL : C_TEXT;
        snprintf(b, sizeof b, "%d", d);
        ui_text_at(c, 10, 4, &font_l, fg, b);
        hijri_t hj = hijri_from_civil(vy, vm, d, st->hijri_adj);
        if (hj.d == 1) snprintf(b, sizeof b, "1 %.3s", HMONTH[hj.m - 1]);
        else snprintf(b, sizeof b, "%d", hj.d);
        lv_obj_t *hl = ui_label(c, &font_s, sel ? 0x2A0B06 : A_PRAY, b);
        lv_obj_align(hl, LV_ALIGN_TOP_RIGHT, -8, 8);
        if (nh) {   // first holiday's name, tiny
            lv_obj_t *t = ui_text_at(c, 8, 32, &font_s, sel ? 0x2A0B06 : joint ? A_CLOCK : A_CAL, hol[0].name);
            lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_CLIP);
            lv_obj_set_size(t, cw - 12, 18);
        }
        int ns = school_count();   // school holidays: a band along the bottom, one piece per school
        for (int k = 0; k < ns; k++) {
            if (!school_on(k, vy, vm, d, NULL)) continue;
            int w = (cw - 16 - (ns - 1) * 3) / ns;
            lv_obj_t *band = ui_box(c, 8 + k * (w + 3), ch - 5, w, 3);
            lv_obj_set_style_radius(band, 2, 0);
            lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(band, lv_color_hex(sel ? 0x2A0B06 : school_color(k)), 0);
        }
    }
    // legend
    int ly = ui_body_h() - 40;
    lv_obj_t *k = ui_box(p, gx, ly + 4, 14, 14);
    lv_obj_set_style_radius(k, 4, 0);
    lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(k, ui_mix(C_CARD, A_CAL, 40), 0);
    ui_text_at(p, gx + 22, ly, &font_s, C_MUTED, T("Public holiday"));
    if (st->country == COUNTRY_ID) {
        k = ui_box(p, gx + 150, ly + 4, 14, 14);
        lv_obj_set_style_radius(k, 4, 0);
        lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(k, ui_mix(C_CARD, A_CLOCK, 40), 0);
        ui_text_at(p, gx + 172, ly, &font_s, C_MUTED, "Cuti bersama");
    }
    int ns = school_count(), lx = st->country == COUNTRY_ID ? 300 : 150;
    for (int i = 0; i < ns; i++) {   // one dash + short name per school
        k = ui_box(p, gx + lx, ly + 9, 18, 4);
        lv_obj_set_style_radius(k, 2, 0);
        lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(k, lv_color_hex(school_color(i)), 0);
        lv_obj_t *t = ui_text_at(p, gx + lx + 26, ly, &font_s, C_MUTED, ns == 1 ? T("School holiday") : school_short(i));
        lv_obj_update_layout(t);
        lx += 26 + lv_obj_get_width(t) + 20;
    }
    if (lx <= 470) ui_text_at(p, gx + 470, ly, &font_s, A_PRAY, T("Small: Hijri day"));
}

static void flags_text(char *b, int n, int flags) {
    snprintf(b, n, "%s%s%s%s", flags & HOL_JOINT ? "Cuti bersama  " : "", flags & HOL_REPLACEMENT ? T("Replacement day  ") : "",
             flags & HOL_TENTATIVE ? T("Date may change (moon sighting)") : "",
             flags & HOL_ESTIMATED ? T("Estimated: not in the table yet") : "");
}

static void details(lv_obj_t *p) {
    const settings_t *st = svc_settings();
    lv_obj_t *c = ui_card(p, 640, 0, 280, ui_body_h() - 12);
    char b[96];
    int wd = weekday(vy, vm, sel_d);
    snprintf(b, sizeof b, "%s, %d", WDAY[wd], vy);
    ui_text_at(c, 20, 14, &font_m, C_MUTED, b);
    snprintf(b, sizeof b, "%d %s", sel_d, MONTH[vm - 1]);
    ui_text_at(c, 20, 38, &font_xl, C_TEXT, b);
    hijri_t hj = hijri_from_civil(vy, vm, sel_d, st->hijri_adj);
    snprintf(b, sizeof b, "%d %s %d H", hj.d, HMONTH[hj.m - 1], hj.y);
    ui_text_at(c, 20, 82, &font_m, A_PRAY, b);
    int y = 116;
    holiday_t hol[4];
    int nh = holidays_on(vy, vm, sel_d, hol, 4);
    for (int i = 0; i < nh && i < 2; i++) {
        lv_obj_t *t = ui_text_at(c, 20, y, &font_m, hol[i].flags & HOL_JOINT ? A_CLOCK : A_CAL, hol[i].name);
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_width(t, 240);
        lv_obj_update_layout(t);
        y += lv_obj_get_height(t) + 2;
        flags_text(b, sizeof b, hol[i].flags);
        if (b[0]) {
            lv_obj_t *f = ui_text_at(c, 20, y, &font_s, C_DIM, b);
            lv_label_set_long_mode(f, LV_LABEL_LONG_MODE_WRAP);
            lv_obj_set_width(f, 240);
            lv_obj_update_layout(f);
            y += lv_obj_get_height(f);
        }
        y += 8;
    }
    sbreak_t sb;
    int ns = school_count(), off = 0;
    for (int k = 0; k < ns; k++) off += school_on(k, vy, vm, sel_d, NULL);
    if (!nh) {
        ui_text_at(c, 20, y, &font_m, C_MUTED, is_weekend(vy, vm, sel_d) ? T("Weekend") : off == ns && ns ? T("No school") : T("Working day"));
        y += 32;
    }
    for (int k = 0; k < ns; k++) {
        if (!school_on(k, vy, vm, sel_d, &sb)) continue;
        snprintf(b, sizeof b, "%s: %s", ns == 1 ? T("School") : school_short(k), sb.name);
        lv_obj_t *t = ui_text_at(c, 20, y, &font_s, school_color(k), b);
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(t, 240, 20);
        y += 24;
    }
    // coming up (from today, not from the day on view)
    y = y < 236 ? 236 : y + 8;
    lv_obj_t *line = ui_box(c, 20, y, 240, 1);
    lv_obj_set_style_bg_color(line, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    ui_text_at(c, 20, y + 10, &font_s, C_MUTED, T("COMING UP"));
    y += 36;
    dt_t now = now_local();
    holiday_t nx[8];
    int n = holidays_next(now.y, now.m, now.d, 366, nx, 8);
    int64_t today = days_from_civil(now.y, now.m, now.d);
    for (int k = 0; k < ns; k++) {   // each school's next (or current) holiday first
        int sl = school_next(k, now.y, now.m, now.d, &sb);
        if (sl > 120) continue;
        uint32_t col = school_color(k);
        if (sl < 0) {   // its next calendar is not published (or not in the list) yet
            snprintf(b, sizeof b, T("%s  next dates not out yet"), school_short(k));
            lv_obj_t *t = ui_text_at(c, 20, y, &font_s, col, b);
            lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_size(t, 240, 20);
            y += 26;
            continue;
        }
        snprintf(b, sizeof b, "%d %s", (int)(sb.from % 100), MONTH3[sb.from / 100 % 100 - 1]);
        ui_text_at(c, 20, y, &font_s, col, sl == 0 ? T("Now") : b);
        if (ns > 1) snprintf(b, sizeof b, "%s  %s", school_short(k), sb.name);
        else snprintf(b, sizeof b, "%s", sb.name);
        lv_obj_t *t = ui_text_at(c, 76, y, &font_s, col, b);
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(t, 136, 20);
        if (sl == 0) {
            int left = school_days_left(&sb, now.y, now.m, now.d);
            snprintf(b, sizeof b, left == 0 ? T("last") : T("%d d"), left);
        } else snprintf(b, sizeof b, T("%d d"), sl);
        lv_obj_t *l = ui_label(c, &font_s, col, b);
        lv_obj_set_pos(l, 214, y);
        y += 26;
    }
    for (int i = 0; i < n && y < ui_body_h() - 60; i++) {
        if (i && nx[i].y == nx[i - 1].y && nx[i].m == nx[i - 1].m && nx[i].d == nx[i - 1].d) continue;
        int left = (int)(days_from_civil(nx[i].y, nx[i].m, nx[i].d) - today);
        snprintf(b, sizeof b, "%d %s", nx[i].d, MONTH3[nx[i].m - 1]);
        ui_text_at(c, 20, y, &font_s, C_TEXT, b);
        lv_obj_t *t = ui_text_at(c, 76, y, &font_s, nx[i].flags & HOL_JOINT ? A_CLOCK : C_TEXT, nx[i].name);
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(t, 136, 20);
        snprintf(b, sizeof b, left == 0 ? T("today") : left == 1 ? T("1 day") : T("%d d"), left);
        lv_obj_t *l = ui_label(c, &font_s, C_MUTED, b);
        lv_obj_set_pos(l, 214, y);
        y += 26;
    }
}

static void rebuild(void) {
    lv_obj_clean(s_root);
    grid(s_root);
    details(s_root);
}

static void build(lv_obj_t *body) {
    dt_t t = now_local();
    if (!vy) { vy = t.y; vm = t.m; sel_d = t.d; }
    s_root = ui_box(body, 0, 4, BODY_W, ui_body_h() - 4);
    rebuild();
}

const app_t APP_CAL = {"calendar", N_("Calendar"), IC_CALENDAR_DAYS,
                       N_("Month view with Hijri dates and the public holidays of your country and state"),
                       A_CAL, build, NULL, false, true};
