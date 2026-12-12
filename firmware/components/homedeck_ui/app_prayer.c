// Prayer — today's times with adhan switches, countdown, qibla compass and the next days.
#include <math.h>
#include <stdio.h>
#include "ui.h"

static lv_obj_t *row[PR_N], *row_cd[PR_N], *row_name[PR_N], *row_time[PR_N], *row_ic[PR_N];
static const char *const ICON[PR_N] = {IC_MOON_STAR, IC_SUNRISE, IC_SUN, IC_CLOUD_SUN, IC_SUNSET, IC_MOON};

static void bell(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    settings_t *s = svc_settings();
    s->adhan[i] = !s->adhan[i];
    svc_settings_save();
    lv_obj_t *b = lv_event_get_current_target(e);
    lv_label_set_text(lv_obj_get_child(b, 0), s->adhan[i] ? IC_BELL : IC_BELL_OFF);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(s->adhan[i] ? A_PRAY : C_DIM), 0);
}

static void list(lv_obj_t *p) {
    lv_obj_t *c = ui_card(p, 24, 8, 520, 512);
    const settings_t *st = svc_settings();
    for (int i = 0; i < PR_N; i++) {
        lv_obj_t *r = ui_box(c, 10, 10 + i * 82, 498, 76);
        lv_obj_set_style_radius(r, 14, 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        row_ic[i] = ui_icon_at(r, 18, 22, &icon_32, C_MUTED, ICON[i]);
        row_name[i] = ui_text_at(r, 66, 20, &font_l, C_TEXT, PRAYER[i]);
        row_cd[i] = ui_text_at(r, 210, 26, &font_m, A_PRAY, "");
        row_time[i] = ui_label(r, &font_xl, C_TEXT, "");
        lv_obj_align(row_time[i], LV_ALIGN_RIGHT_MID, -84, 0);
        if (i != PR_SUNRISE) {
            lv_obj_t *b = ui_box(r, 420, 10, 64, 56);
            lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_radius(b, 12, 0);
            lv_obj_t *ic = ui_label(b, &icon_32, st->adhan[i] ? A_PRAY : C_DIM, st->adhan[i] ? IC_BELL : IC_BELL_OFF);
            lv_obj_center(ic);
            lv_obj_add_event_cb(b, bell, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        }
        row[i] = r;
    }
}

static void compass(lv_obj_t *p) {
    const settings_t *st = svc_settings();
    lv_obj_t *c = ui_card(p, 560, 8, 352, 300);
    ui_text_at(c, 20, 16, &font_m, C_TEXT, T("Qibla"));
    double q = qibla_bearing(st->lat, st->lon);
    char b[48];
    snprintf(b, sizeof b, T("%.1f\xC2\xB0 from north"), q);
    ui_text_at(c, 20, 42, &font_s, C_MUTED, b);
    const int cx = 176, cy = 170, r = 100;
    lv_obj_t *ring = ui_box(c, cx - r, cy - r, 2 * r, 2 * r);
    lv_obj_set_style_radius(ring, r, 0);
    lv_obj_set_style_border_color(ring, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_border_width(ring, 3, 0);
    static const char *card[4] = {N_("N"), N_("E"), N_("S"), N_("W")};
    for (int i = 0; i < 4; i++) {
        double a = i * 90 * 3.14159265 / 180;
        lv_obj_t *l = ui_label(c, &font_m, i == 0 ? C_BAD : C_MUTED, T(card[i]));
        lv_obj_update_layout(l);
        lv_obj_set_pos(l, cx + (int)(sin(a) * (r - 22)) - lv_obj_get_width(l) / 2,
                       cy - (int)(cos(a) * (r - 22)) - lv_obj_get_height(l) / 2);
    }
    double a = q * 3.14159265 / 180;
    static lv_point_precise_t pts[2];
    pts[0].x = cx; pts[0].y = cy;
    pts[1].x = cx + sin(a) * (r - 8); pts[1].y = cy - cos(a) * (r - 8);
    lv_obj_t *ln = lv_line_create(c);
    lv_line_set_points(ln, pts, 2);
    lv_obj_set_style_line_width(ln, 6, 0);
    lv_obj_set_style_line_rounded(ln, true, 0);
    lv_obj_set_style_line_color(ln, lv_color_hex(A_PRAY), 0);
    lv_obj_t *k = ui_label(c, &icon_32, A_PRAY, IC_MOSQUE);
    lv_obj_update_layout(k);
    lv_obj_set_pos(k, cx + (int)(sin(a) * (r + 28)) - 16, cy - (int)(cos(a) * (r + 28)) - 16);
    lv_obj_t *hub = ui_box(c, cx - 8, cy - 8, 16, 16);
    lv_obj_set_style_radius(hub, 8, 0);
    lv_obj_set_style_bg_color(hub, lv_color_hex(C_TEXT), 0);
    lv_obj_set_style_bg_opa(hub, LV_OPA_COVER, 0);
}

static void week(lv_obj_t *p) {
    const settings_t *st = svc_settings();
    lv_obj_t *c = ui_card(p, 560, 324, 352, 196);
    char b[96];
    snprintf(b, sizeof b, T("%s  \xC2\xB7  Fajr %d\xC2\xB0  Isha %d\xC2\xB0  \xC2\xB7  %s"), st->city,
             st->fajr_deg10 / 10, st->isha_deg10 / 10, st->asr_factor == 1 ? "Shafi'i" : "Hanafi");
    ui_text_at(c, 18, 14, &font_s, C_MUTED, b);
    static const int show[5] = {PR_FAJR, PR_DHUHR, PR_ASR, PR_MAGHRIB, PR_ISHA};
    static const char *ab[5] = {N_("Subuh"), N_("Zohor"), N_("Asar"), N_("Mgrb"), N_("Isyak")};
    for (int i = 0; i < 5; i++) ui_text_at(c, 84 + i * 52, 42, &font_s, C_DIM, T(ab[i]));
    dt_t n = now_local();
    int64_t z0 = days_from_civil(n.y, n.m, n.d);
    for (int d = 1; d <= 4; d++) {
        int y, m, dd, t[PR_N];
        civil_from_days(z0 + d, &y, &m, &dd);
        prayer_times(y, m, dd, t);
        snprintf(b, sizeof b, "%s %d", WDAY3[weekday(y, m, dd)], dd);
        ui_text_at(c, 18, 40 + d * 32, &font_s, C_MUTED, b);
        for (int i = 0; i < 5; i++) {
            fmt_hm(b, t[show[i]], true);
            ui_text_at(c, 84 + i * 52, 40 + d * 32, &font_s, C_TEXT, b);
        }
    }
}

static void build(lv_obj_t *body) {
    list(body);
    compass(body);
    week(body);
}

static void tick(void) {
    const settings_t *st = svc_settings();
    dt_t n = now_local();
    int t[PR_N];
    prayer_times(n.y, n.m, n.d, t);
    next_prayer_t np = next_prayer();
    int cur = current_prayer(t, n.h * 60 + n.mi);
    char b[32];
    for (int i = 0; i < PR_N; i++) {
        fmt_hm(b, t[i], st->h24);
        ui_set_text(row_time[i], b);
        bool nx = i == np.idx && !np.tomorrow, cu = i == cur;
        lv_obj_set_style_bg_color(row[i], nx ? ui_mix(C_CARD, A_PRAY, 26) : cu ? lv_color_hex(C_CARD2) : lv_color_hex(C_CARD), 0);
        lv_obj_set_style_text_color(row_ic[i], lv_color_hex(nx || cu ? A_PRAY : C_MUTED), 0);
        if (nx) {
            fmt_countdown(b, np.secs_left);
            char l[40];
            snprintf(l, sizeof l, T("in %s"), b);
            ui_set_text(row_cd[i], l);
        } else {
            ui_set_text(row_cd[i], cu && i != PR_SUNRISE ? T("now") : "");
        }
    }
}

const app_t APP_PRAY = {"prayer", N_("Prayer times"), IC_MOSQUE,
                        N_("JAKIM-style times, adhan per prayer, qibla, the coming days"),
                        A_PRAY, build, tick, false, true};
