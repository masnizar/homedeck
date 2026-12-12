// Clock — a large clock with a seconds bar and world clocks; Night — dim red bedside clock.
#include <math.h>
#include <stdio.h>
#include "ui.h"

// zones without daylight saving, so a fixed offset stays right all year
static const struct { const char *city; int off; } ZONES[] = {
    {"Jakarta", 420}, {"Makkah", 180}, {"Dubai", 240}, {"New Delhi", 330},
};
#define NZ 4

static lv_obj_t *c_time, *c_date, *c_bar, *c_sec, *z_time[NZ], *z_diff[NZ], *c_alarm, *c_alarm_in;

static void alarms_click(lv_event_t *e) { (void)e; alarm_panel(-1); }

static void clock_build(lv_obj_t *body) {
    c_time = ui_label(body, &font_giant, C_TEXT, "");
    lv_obj_align(c_time, LV_ALIGN_TOP_MID, 0, 6);
    c_date = ui_label(body, &font_xl, C_MUTED, "");
    lv_obj_align(c_date, LV_ALIGN_TOP_MID, 0, 334);
    lv_obj_t *track = ui_box(body, 168, 314, 600, 6);
    lv_obj_set_style_bg_color(track, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 3, 0);
    c_bar = ui_box(track, 0, 0, 0, 6);
    lv_obj_set_style_bg_color(c_bar, lv_color_hex(A_CLOCK), 0);
    lv_obj_set_style_bg_opa(c_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c_bar, 3, 0);
    c_sec = ui_text_at(body, 784, 300, &font_l, A_CLOCK, "");
    int w = (BODY_W - 48 - 4 * 12) / (NZ + 1);
    for (int i = 0; i < NZ; i++) {
        lv_obj_t *k = ui_card(body, 24 + i * (w + 12), 400, w, 120);
        ui_text_at(k, 16, 14, &font_m, C_MUTED, ZONES[i].city);
        z_time[i] = ui_text_at(k, 16, 42, &font_xl, C_TEXT, "");
        z_diff[i] = ui_text_at(k, 16, 88, &font_s, C_DIM, "");
    }
    lv_obj_t *k = ui_card(body, 24 + NZ * (w + 12), 400, w, 120);   // the next alarm; tap for the list
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(k, ui_mix(C_CARD, A_CLOCK, 14), 0);
    lv_obj_add_event_cb(k, alarms_click, LV_EVENT_CLICKED, NULL);
    ui_icon_at(k, 16, 14, &icon_22, A_CLOCK, IC_ALARM_CLOCK);
    ui_text_at(k, 46, 14, &font_m, A_CLOCK, T("Alarms"));
    c_alarm = ui_text_at(k, 16, 42, &font_xl, C_TEXT, "");
    c_alarm_in = ui_text_at(k, 16, 88, &font_s, C_DIM, "");
}

static void clock_tick(void) {
    const settings_t *st = svc_settings();
    int64_t now = svc_now();
    dt_t n;
    dt_local(now, st->tz_min, &n);
    char b[64];
    int h = st->h24 ? n.h : (n.h % 12 ? n.h % 12 : 12);
    snprintf(b, sizeof b, st->h24 ? "%02d:%02d" : "%d:%02d", h, n.mi);
    ui_set_text(c_time, b);
    snprintf(b, sizeof b, "%s, %d %s %d", WDAY[n.wday], n.d, MONTH[n.m - 1], n.y);
    ui_set_text(c_date, b);
    lv_obj_set_width(c_bar, 600 * (n.s + 1) / 60);
    snprintf(b, sizeof b, "%02d", n.s);
    ui_set_text(c_sec, b);
    for (int i = 0; i < NZ; i++) {
        dt_t z;
        dt_local(now, ZONES[i].off, &z);
        fmt_hm(b, z.h * 60 + z.mi, st->h24);
        ui_set_text(z_time[i], b);
        int d = ZONES[i].off - st->tz_min;
        int64_t dd = days_from_civil(z.y, z.m, z.d) - days_from_civil(n.y, n.m, n.d);
        snprintf(b, sizeof b, T("%s%d%s h%s"), d >= 0 ? "+" : "-", (d < 0 ? -d : d) / 60,
                 (d < 0 ? -d : d) % 60 ? ":30" : "", dd > 0 ? T(", tomorrow") : dd < 0 ? T(", yesterday") : "");
        ui_set_text(z_diff[i], b);
    }
    int64_t in;
    int ai = alarm_next(&in);
    if (ai < 0) { ui_set_text(c_alarm, T("Off")); ui_set_text(c_alarm_in, T("tap to set one")); return; }
    dt_t at;
    dt_local(now + in, st->tz_min, &at);
    fmt_hm(b, at.h * 60 + at.mi, st->h24);
    ui_set_text(c_alarm, b);
    int64_t dd = days_from_civil(at.y, at.m, at.d) - days_from_civil(n.y, n.m, n.d);
    snprintf(b, sizeof b, T("%s, in %dh %02dm"), dd == 0 ? T("today") : dd == 1 ? T("tomorrow") : WDAY3[at.wday], (int)(in / 3600), (int)(in / 60 % 60));
    ui_set_text(c_alarm_in, b);
}

const app_t APP_CLOCK = {"clock", N_("Clock"), IC_CLOCK, N_("Big clock and world clocks"),
                         A_CLOCK, clock_build, clock_tick, false, true};

// ---------- Night (stand-by clock) ----------
// Several faces like a phone's stand-by mode: swipe up/down = next face, swipe left/right = colour,
// tap = back to Today. The choice is kept in the settings. Everything drifts a few pixels per minute.
enum { F_BIG, F_ANALOG, F_SPLIT, F_RING, F_WORDS, F_BOLD, F_N };   // new faces go at the end (saved in the settings)
static const char *FACE_NAME[F_N] = {N_("Big digits"), N_("Analog"), N_("Split"), N_("Prayer ring"), N_("Words"), N_("Bold")};
#define TN 5
static const uint32_t TINT[TN][2] = {{0x8A2222, 0x4A1414}, {0xB07A1E, 0x5C4012}, {0xA8AEB8, 0x50555E}, {0x1F9C7A, 0x0F4F3E},
                                     {0x1F64D8, 0x0F3270}};
static const char *TINT_NAME[TN] = {N_("Red"), N_("Amber"), N_("White"), N_("Teal"), N_("Blue")};
static lv_obj_t *n_root, *n_face, *n_time, *n_info, *n_sub, *n_arc, *n_toast, *n_hand[3], *n_time2;
static lv_obj_t *n_dig[4], *n_dot[2];   // Bold: four overlapping digits and the two dots of the colon
static lv_point_precise_t n_pts[3][2];
static lv_obj_t *n_al_ic, *n_al;   // next alarm, top right
static uint32_t n_toast_at;

static uint32_t fg(void) { return TINT[svc_settings()->night_color % TN][0]; }
static uint32_t dim(void) { return TINT[svc_settings()->night_color % TN][1]; }

static void night_wake(lv_event_t *e) { (void)e; ui_open(&APP_HOME); }

static void toast(const char *t) {
    ui_set_text(n_toast, t);
    lv_obj_set_style_text_color(n_toast, lv_color_hex(fg()), 0);
    lv_obj_align(n_toast, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_remove_flag(n_toast, LV_OBJ_FLAG_HIDDEN);
    n_toast_at = lv_tick_get();
}

static lv_obj_t *hand(lv_obj_t *p, int k, int width, uint32_t color) {
    lv_obj_t *l = lv_line_create(p);
    lv_line_set_points_mutable(l, n_pts[k], 2);
    lv_obj_set_style_line_width(l, width, 0);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    return l;
}

static void face_build(void) {
    if (n_face) lv_obj_delete(n_face);
    n_face = ui_box(n_root, 0, 0, SCR_W, SCR_H);
    lv_obj_remove_flag(n_face, LV_OBJ_FLAG_CLICKABLE);
    n_time = n_info = n_sub = n_arc = NULL;
    for (int i = 0; i < 3; i++) n_hand[i] = NULL;
    for (int i = 0; i < 4; i++) n_dig[i] = NULL;
    switch (svc_settings()->night_face % F_N) {
        case F_BIG:
            n_time = ui_label(n_face, &font_giant, fg(), "");
            n_info = ui_label(n_face, &font_l, dim(), "");
            break;
        case F_ANALOG: {
            const int cx = 300, cy = 300, r = 250;
            lv_obj_t *dial = ui_box(n_face, cx - r, cy - r, 2 * r, 2 * r);
            lv_obj_set_style_radius(dial, r, 0);
            lv_obj_set_style_border_color(dial, lv_color_hex(dim()), 0);
            lv_obj_set_style_border_width(dial, 3, 0);
            static lv_point_precise_t ticks[12][2];
            for (int i = 0; i < 12; i++) {
                double a = i * 30 * 3.14159265 / 180;
                int in = i % 3 ? 222 : 200;
                ticks[i][0].x = cx + sin(a) * in; ticks[i][0].y = cy - cos(a) * in;
                ticks[i][1].x = cx + sin(a) * 236; ticks[i][1].y = cy - cos(a) * 236;
                lv_obj_t *l = lv_line_create(n_face);
                lv_line_set_points(l, ticks[i], 2);
                lv_obj_set_style_line_width(l, i % 3 ? 4 : 8, 0);
                lv_obj_set_style_line_color(l, lv_color_hex(i % 3 ? dim() : fg()), 0);
                lv_obj_set_style_line_rounded(l, true, 0);
            }
            n_hand[0] = hand(n_face, 0, 14, fg());
            n_hand[1] = hand(n_face, 1, 9, fg());
            n_hand[2] = hand(n_face, 2, 3, dim());
            lv_obj_t *hub = ui_box(n_face, cx - 12, cy - 12, 24, 24);
            lv_obj_set_style_radius(hub, 12, 0);
            lv_obj_set_style_bg_opa(hub, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(hub, lv_color_hex(fg()), 0);
            n_info = ui_text_at(n_face, 620, 200, &font_xxl, fg(), "");
            n_sub = ui_text_at(n_face, 624, 280, &font_l, dim(), "");
            lv_label_set_long_mode(n_sub, LV_LABEL_LONG_MODE_WRAP);
            lv_obj_set_width(n_sub, 360);
            break;
        }
        case F_SPLIT:
            n_time = ui_text_at(n_face, 60, 40, &font_giant, fg(), "");
            n_time2 = ui_text_at(n_face, 60, 290, &font_giant, dim(), "");
            n_info = ui_text_at(n_face, 600, 150, &font_xxl, fg(), "");
            n_sub = ui_text_at(n_face, 604, 236, &font_l, dim(), "");
            lv_label_set_long_mode(n_sub, LV_LABEL_LONG_MODE_WRAP);
            lv_obj_set_width(n_sub, 380);
            break;
        case F_RING:
            n_arc = lv_arc_create(n_face);
            lv_obj_set_size(n_arc, 500, 500);
            lv_obj_align(n_arc, LV_ALIGN_CENTER, 0, 0);
            lv_arc_set_rotation(n_arc, 270);
            lv_arc_set_bg_angles(n_arc, 0, 360);
            lv_arc_set_range(n_arc, 0, 1000);
            lv_obj_remove_style(n_arc, NULL, LV_PART_KNOB);
            lv_obj_remove_flag(n_arc, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_arc_width(n_arc, 18, 0);
            lv_obj_set_style_arc_width(n_arc, 18, LV_PART_INDICATOR);
            lv_obj_set_style_arc_color(n_arc, lv_color_hex(0x1A1010), 0);
            lv_obj_set_style_arc_color(n_arc, lv_color_hex(fg()), LV_PART_INDICATOR);
            n_time = ui_label(n_face, &font_clock, fg(), "");
            n_info = ui_label(n_face, &font_l, dim(), "");
            break;
        case F_BOLD:   // rounded heavy digits that overlap a little, the colon as two dots on top
            for (int i = 0; i < 4; i++) {
                n_dig[i] = ui_label(n_face, &font_bold, fg(), "");
                lv_obj_set_style_opa(n_dig[i], LV_OPA_80, 0);   // where two digits overlap it is brighter
            }
            for (int i = 0; i < 2; i++) {
                n_dot[i] = ui_box(n_face, 0, 0, 44, 44);
                lv_obj_set_style_radius(n_dot[i], 22, 0);
                lv_obj_set_style_bg_color(n_dot[i], ui_mix(fg(), 0xFFFFFF, 35), 0);
                lv_obj_set_style_bg_opa(n_dot[i], LV_OPA_70, 0);
                lv_obj_align(n_dot[i], LV_ALIGN_CENTER, 0, i ? 48 : -66);
            }
            break;
        default:
            n_time = ui_text_at(n_face, 70, 40, &font_words, fg(), "");
            lv_obj_set_style_text_line_space(n_time, -12, 0);
            n_info = ui_text_at(n_face, 76, 500, &font_l, dim(), "");
            break;
    }
    lv_obj_move_foreground(n_toast);
}

static void night_gesture(lv_event_t *e) {
    lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    settings_t *s = svc_settings();
    if (d == LV_DIR_TOP || d == LV_DIR_BOTTOM) {
        s->night_face = (s->night_face + (d == LV_DIR_TOP ? 1 : F_N - 1)) % F_N;
        face_build();
        toast(T(FACE_NAME[s->night_face]));
    } else if (d == LV_DIR_LEFT || d == LV_DIR_RIGHT) {
        s->night_color = (s->night_color + (d == LV_DIR_LEFT ? 1 : TN - 1)) % TN;
        face_build();
        toast(T(TINT_NAME[s->night_color]));
    } else {
        return;
    }
    svc_settings_save();
    lv_indev_wait_release(lv_indev_active());   // a swipe is not also a tap
}

void night_next_face(void) {   // simulator screenshots
    settings_t *s = svc_settings();
    s->night_face = (s->night_face + 1) % F_N;
    if (ui_current() == &APP_NIGHT) face_build();
}

static void night_build(lv_obj_t *body) {
    n_root = body;
    n_face = NULL;
    lv_obj_set_style_bg_color(body, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_add_flag(body, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(body, night_wake, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(body, night_gesture, LV_EVENT_GESTURE, NULL);
    n_toast = ui_label(body, &font_m, 0x8A2222, "");
    lv_obj_add_flag(n_toast, LV_OBJ_FLAG_HIDDEN);
    face_build();
    n_al = ui_label(body, &font_m, dim(), "");
    n_al_ic = ui_label(body, &icon_22, dim(), IC_ALARM_CLOCK);
}

static const char *NUM[] = {N_("twelve"), N_("one"), N_("two"), N_("three"), N_("four"), N_("five"), N_("six"), N_("seven"),
                            N_("eight"), N_("nine"), N_("ten"), N_("eleven"), N_("twelve")};

static void words(char *b, int n, int h, int mi) {
    int r = (mi + 2) / 5 * 5;   // nearest five minutes
    int hh = (r > 30 ? h + 1 : h) % 12;
    // one whole sentence per five minutes, so another language can put the hour where it belongs
    static const char *FMT[] = {N_("It is\n%s\no'clock"), N_("It is\nfive past\n%s"), N_("It is\nten past\n%s"),
                                N_("It is\nquarter past\n%s"), N_("It is\ntwenty past\n%s"), N_("It is\ntwenty-five past\n%s"),
                                N_("It is\nhalf past\n%s"), N_("It is\ntwenty-five to\n%s"), N_("It is\ntwenty to\n%s"),
                                N_("It is\nquarter to\n%s"), N_("It is\nten to\n%s"), N_("It is\nfive to\n%s")};
    snprintf(b, n, T(FMT[r / 5 % 12]), T(NUM[hh]));
}

static void night_tick(void) {
    const settings_t *st = svc_settings();
    dt_t n = now_local();
    char b[128], hm[16], cd[24];
    next_prayer_t np = next_prayer();
    fmt_hm(hm, np.at_min, st->h24);
    fmt_countdown(cd, np.secs_left);
    int dx = (n.mi % 7) * 4 - 12, dy = (n.mi % 5) * 4 - 8;   // burn-in drift
    lv_obj_set_pos(n_face, dx, dy);
    int hh = st->h24 ? n.h : (n.h % 12 ? n.h % 12 : 12);
    switch (st->night_face % F_N) {
        case F_BIG:
            snprintf(b, sizeof b, "%02d:%02d", hh, n.mi);
            ui_set_text(n_time, b);
            lv_obj_align(n_time, LV_ALIGN_CENTER, 0, -40);
            snprintf(b, sizeof b, T("%s %d %s   \xC2\xB7   %s %s  (in %s)"), WDAY3[n.wday], n.d, MONTH3[n.m - 1], PRAYER[np.idx], hm, cd);
            ui_set_text(n_info, b);
            lv_obj_align(n_info, LV_ALIGN_BOTTOM_MID, 0, -60);
            break;
        case F_ANALOG: {
            const int cx = 300, cy = 300;
            double a[3] = {((n.h % 12) + n.mi / 60.0) * 30, (n.mi + n.s / 60.0) * 6, n.s * 6};
            const int len[3] = {130, 200, 215};
            for (int k = 0; k < 3; k++) {
                double r = a[k] * 3.14159265 / 180;
                n_pts[k][0].x = cx - sin(r) * 24; n_pts[k][0].y = cy + cos(r) * 24;
                n_pts[k][1].x = cx + sin(r) * len[k]; n_pts[k][1].y = cy - cos(r) * len[k];
                lv_line_set_points_mutable(n_hand[k], n_pts[k], 2);
            }
            snprintf(b, sizeof b, "%s %d", WDAY3[n.wday], n.d);
            ui_set_text(n_info, b);
            hijri_t h = hijri_from_civil(n.y, n.m, n.d, st->hijri_adj);
            snprintf(b, sizeof b, "%s %d\n%d %s\n\n%s %s", MONTH[n.m - 1], n.y, h.d, HMONTH[h.m - 1], PRAYER[np.idx], hm);
            ui_set_text(n_sub, b);
            break;
        }
        case F_SPLIT: {
            snprintf(b, sizeof b, "%02d", hh);
            ui_set_text(n_time, b);
            snprintf(b, sizeof b, "%02d", n.mi);
            ui_set_text(n_time2, b);
            snprintf(b, sizeof b, "%s", WDAY[n.wday]);
            ui_set_text(n_info, b);
            hijri_t h = hijri_from_civil(n.y, n.m, n.d, st->hijri_adj);
            const weather_t *w = svc_weather();
            char wx[32] = "";
            if (w->valid) snprintf(wx, sizeof wx, "\n%.0f\xC2\xB0  %s", w->temp, wmo_text(w->code));
            snprintf(b, sizeof b, T("%d %s %d\n%d %s %d H\n\n%s %s, in %s%s"), n.d, MONTH[n.m - 1], n.y, h.d, HMONTH[h.m - 1], h.y,
                     PRAYER[np.idx], hm, cd, wx);
            ui_set_text(n_sub, b);
            break;
        }
        case F_RING: {
            snprintf(b, sizeof b, "%02d:%02d", hh, n.mi);
            ui_set_text(n_time, b);
            lv_obj_align(n_time, LV_ALIGN_CENTER, 0, -20);
            snprintf(b, sizeof b, "%s %s  \xC2\xB7  %s", PRAYER[np.idx], hm, cd);
            ui_set_text(n_info, b);
            lv_obj_align(n_info, LV_ALIGN_CENTER, 0, 90);
            int t[PR_N];
            prayer_times(n.y, n.m, n.d, t);
            int cur = current_prayer(t, n.h * 60 + n.mi);
            int prev = cur >= 0 ? t[cur] : t[PR_ISHA] - 1440;
            int gap = (np.tomorrow ? 1440 + np.at_min : np.at_min) - prev;
            int pm = gap > 0 ? 1000 - (int)(np.secs_left / 60) * 1000 / gap : 0;
            lv_arc_set_value(n_arc, pm < 0 ? 0 : pm > 1000 ? 1000 : pm);
            break;
        }
        case F_BOLD: {
            char d[5];
            snprintf(d, sizeof d, "%02d%02d", hh % 100, n.mi);
            static const int X[4] = {-357, -150, 150, 357};   // digit centres: the pairs overlap, a gap for the colon
            for (int i = 0; i < 4; i++) {
                char c[2] = {d[i], 0};
                ui_set_text(n_dig[i], c);
                lv_obj_align(n_dig[i], LV_ALIGN_CENTER, X[i], -10);
            }
            break;
        }
        default:
            words(b, sizeof b, n.h, n.mi);
            ui_set_text(n_time, b);
            snprintf(b, sizeof b, "%s %d %s   \xC2\xB7   %s %s", WDAY[n.wday], n.d, MONTH[n.m - 1], PRAYER[np.idx], hm);
            ui_set_text(n_info, b);
            break;
    }
    int64_t in;   // the next alarm within a day, small in the corner
    int ai = alarm_next(&in);
    if (ai >= 0 && in < 86400) {
        dt_t at;
        dt_local(svc_now() + in, st->tz_min, &at);
        fmt_hm(b, at.h * 60 + at.mi, st->h24);
        ui_set_text(n_al, b);
        lv_obj_set_style_text_color(n_al, lv_color_hex(fg()), 0);   // the colour follows the swipe
        lv_obj_set_style_text_color(n_al_ic, lv_color_hex(fg()), 0);
        lv_obj_align(n_al, LV_ALIGN_TOP_RIGHT, -24, 18);
        lv_obj_align_to(n_al_ic, n_al, LV_ALIGN_OUT_LEFT_MID, -8, 0);
        lv_obj_remove_flag(n_al, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(n_al_ic, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(n_al, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(n_al_ic, LV_OBJ_FLAG_HIDDEN);
    }
    if (!lv_obj_has_flag(n_toast, LV_OBJ_FLAG_HIDDEN) && lv_tick_get() - n_toast_at > 1500) lv_obj_add_flag(n_toast, LV_OBJ_FLAG_HIDDEN);
}

const app_t APP_NIGHT = {"night", N_("Night clock"), IC_MOON, N_("Stand-by clock: 6 faces, 5 colours, swipe to change"),
                         A_NIGHT, night_build, night_tick, true, false};
