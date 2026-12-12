// HomeDeck — shell: rail, top bar, app switching, idle behaviour, widget helpers.
#include <stdio.h>
#include <string.h>
#include "ui.h"

const app_t *const APPS[] = {&APP_HOME, &APP_CLOCK, &APP_CAL, &APP_PRAY, &APP_AZAN, &APP_QURAN, &APP_WX, &APP_AIR,
                             &APP_PHOTO, &APP_FAMILY, &APP_HOMECTL, &APP_HUB, &APP_VOICE, &APP_FOCUS,
                             &APP_TENNIS, &APP_MARKET, &APP_NET, &APP_NIGHT, &APP_STATUS, &APP_SET};
const int APP_COUNT = sizeof(APPS) / sizeof(APPS[0]);

static const app_t *s_app;
static lv_obj_t *s_rail, *s_main, *s_bar, *s_body;
static lv_obj_t *s_bar_title, *s_bar_icon, *s_bar_time, *s_bar_pray, *s_bar_wifi, *s_bar_date, *s_bar_air;
static lv_obj_t *s_rail_btn[8];
static const app_t *s_rail_app[8];
static int s_rail_n;
static int s_body_h;

// ---------- widgets ----------
lv_color_t ui_mix(uint32_t a, uint32_t b, int pct) {
    return lv_color_mix(lv_color_hex(b), lv_color_hex(a), (uint8_t)(pct * 255 / 100));
}

lv_obj_t *ui_box(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *ui_card(lv_obj_t *p, int x, int y, int w, int h) {
    lv_obj_t *o = ui_box(p, x, y, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, 18, 0);
    lv_obj_set_style_border_color(o, lv_color_hex(0x222935), 0);
    lv_obj_set_style_border_width(o, 1, 0);
    return o;
}

lv_obj_t *ui_label(lv_obj_t *p, const lv_font_t *f, uint32_t c, const char *t) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    lv_label_set_text(l, t ? T(t) : "");   // every label shows the screen language
    return l;
}

lv_obj_t *ui_text_at(lv_obj_t *p, int x, int y, const lv_font_t *f, uint32_t c, const char *t) {
    lv_obj_t *l = ui_label(p, f, c, t);
    lv_obj_set_pos(l, x, y);
    return l;
}

lv_obj_t *ui_icon_at(lv_obj_t *p, int x, int y, const lv_font_t *f, uint32_t c, const char *g) {
    return ui_text_at(p, x, y, f, c, g);
}

void ui_set_text(lv_obj_t *l, const char *t) {
    t = T(t);
    if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t);
}

lv_obj_t *ui_button(lv_obj_t *p, int x, int y, int w, int h, const char *icon, const char *txt,
                    uint32_t color, lv_event_cb_t cb, void *user) {
    lv_obj_t *b = ui_box(p, x, y, w, h);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(b, ui_mix(C_CARD2, color, 18), 0);
    lv_obj_set_style_bg_color(b, ui_mix(C_CARD2, color, 40), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(b, h / 2 > 16 ? 16 : h / 2, 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(b, 10, 0);
    if (icon) ui_label(b, h >= 64 ? &icon_32 : &icon_22, color, icon);
    if (txt) ui_label(b, h >= 64 ? &font_l : &font_m, C_TEXT, txt);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    return b;
}

lv_obj_t *ui_pill(lv_obj_t *p, int x, int y, const char *t, uint32_t bg, uint32_t fg) {
    lv_obj_t *l = ui_label(p, &font_s, fg, t);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_style_bg_color(l, ui_mix(C_CARD, bg, 28), 0);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(l, 20, 0);
    lv_obj_set_style_pad_hor(l, 12, 0);
    lv_obj_set_style_pad_ver(l, 4, 0);
    return l;
}

static void toggle_paint(lv_obj_t *t, bool on, uint32_t color) {
    lv_obj_t *knob = lv_obj_get_child(t, 0);
    lv_obj_set_style_bg_color(t, on ? lv_color_hex(color) : lv_color_hex(C_LINE), 0);
    lv_obj_set_x(knob, on ? 30 : 4);
}

static void toggle_click(lv_event_t *e) {
    lv_obj_t *t = lv_event_get_current_target(e);
    bool on = !lv_obj_has_state(t, LV_STATE_CHECKED);
    if (on) lv_obj_add_state(t, LV_STATE_CHECKED);
    else lv_obj_remove_state(t, LV_STATE_CHECKED);
    toggle_paint(t, on, (uint32_t)(uintptr_t)lv_obj_get_user_data(t));
}

lv_obj_t *ui_toggle(lv_obj_t *p, int x, int y, bool on, uint32_t color, lv_event_cb_t cb, void *user) {
    lv_obj_t *t = ui_box(p, x, y, 60, 34);
    lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(t, 12);
    lv_obj_set_style_radius(t, 17, 0);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
    lv_obj_set_user_data(t, (void *)(uintptr_t)color);
    lv_obj_t *k = ui_box(t, 4, 4, 26, 26);
    lv_obj_set_style_radius(k, 13, 0);
    lv_obj_set_style_bg_color(k, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(k, LV_OPA_COVER, 0);
    if (on) lv_obj_add_state(t, LV_STATE_CHECKED);
    toggle_paint(t, on, color);
    lv_obj_add_event_cb(t, toggle_click, LV_EVENT_CLICKED, NULL);
    if (cb) lv_obj_add_event_cb(t, cb, LV_EVENT_CLICKED, user);
    return t;
}

static void free_points(lv_event_t *e) { lv_free(lv_event_get_user_data(e)); }

void ui_sparkline(lv_obj_t *p, int x, int y, int w, int h, const float *v, int n, uint32_t color) {
    if (n < 2) return;
    float lo = v[0], hi = v[0];
    for (int i = 1; i < n; i++) {
        if (v[i] < lo) lo = v[i];
        if (v[i] > hi) hi = v[i];
    }
    if (hi - lo < 1e-6f) hi = lo + 1;
    lv_point_precise_t *pts = lv_malloc(sizeof(lv_point_precise_t) * n);
    for (int i = 0; i < n; i++) {
        pts[i].x = (lv_value_precise_t)(i * (w - 1) / (n - 1));
        pts[i].y = (lv_value_precise_t)(h - 3 - (v[i] - lo) / (hi - lo) * (h - 6));
    }
    lv_obj_t *l = lv_line_create(p);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, w, h);
    lv_line_set_points(l, pts, n);
    lv_obj_set_style_line_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_line_width(l, 3, 0);
    lv_obj_set_style_line_rounded(l, true, 0);
    lv_obj_add_event_cb(l, free_points, LV_EVENT_DELETE, pts);
}

// ---------- shell ----------
static void rail_click(lv_event_t *e) { ui_open((const app_t *)lv_event_get_user_data(e)); }

static void rail_paint(void) {
    for (int i = 0; i < s_rail_n; i++) {
        bool on = s_rail_app[i] == s_app || (s_rail_app[i] == &APP_APPS && s_app && !s_app->rail);
        lv_obj_t *b = s_rail_btn[i];
        uint32_t c = s_rail_app[i]->color;
        lv_obj_set_style_bg_color(b, on ? ui_mix(C_RAIL, c, 22) : lv_color_hex(C_RAIL), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(on ? c : C_MUTED), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 1), lv_color_hex(on ? C_TEXT : C_DIM), 0);
    }
}

static void build_rail(lv_obj_t *scr) {
    s_rail = ui_box(scr, 0, 0, RAIL_W, SCR_H);
    lv_obj_set_style_bg_color(s_rail, lv_color_hex(C_RAIL), 0);
    lv_obj_set_style_bg_opa(s_rail, LV_OPA_COVER, 0);
    const app_t *list[] = {&APP_HOME, &APP_CLOCK, &APP_CAL, &APP_PRAY, &APP_WX, &APP_HOMECTL, &APP_APPS};
    s_rail_n = 7;
    int step = (SCR_H - 16) / s_rail_n;
    for (int i = 0; i < s_rail_n; i++) {
        lv_obj_t *b = ui_box(s_rail, 8, 8 + i * step, RAIL_W - 16, step - 8);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(b, 16, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(b, 2, 0);
        ui_label(b, &icon_32, C_MUTED, list[i]->icon);
        const char *short_name = list[i] == &APP_HOMECTL ? T("Home") : list[i] == &APP_PRAY ? T("Prayer")
                                 : list[i] == &APP_APPS && i18n_lang() == LANG_ID ? T("Apps") : list[i]->name;   // "Semua aplikasi" is too wide
        ui_label(b, &font_s, C_DIM, short_name);
        lv_obj_add_event_cb(b, rail_click, LV_EVENT_CLICKED, (void *)list[i]);
        s_rail_btn[i] = b;
        s_rail_app[i] = list[i];
    }
}

static void build_bar(void) {
    s_bar = ui_box(s_main, 0, 0, BODY_W, BAR_H);
    s_bar_icon = ui_icon_at(s_bar, PAD + 4, 16, &icon_32, C_TEXT, "");
    s_bar_title = ui_text_at(s_bar, PAD + 52, 16, &font_l, C_TEXT, "");
    s_bar_time = ui_label(s_bar, &font_l, C_TEXT, "");
    lv_obj_align(s_bar_time, LV_ALIGN_RIGHT_MID, -PAD, 0);
    s_bar_date = ui_label(s_bar, &font_m, C_MUTED, "");
    lv_obj_align_to(s_bar_date, s_bar_time, LV_ALIGN_OUT_LEFT_MID, -14, 0);
    s_bar_wifi = ui_label(s_bar, &icon_22, C_MUTED, IC_WIFI);
    s_bar_pray = ui_label(s_bar, &font_m, A_PRAY, "");
    s_bar_air = ui_pill(s_bar, 0, 0, "", C_BAD, C_BAD);
    lv_obj_add_flag(s_bar_air, LV_OBJ_FLAG_HIDDEN);
}

static void bar_tick(void) {
    if (!s_bar || lv_obj_has_flag(s_bar, LV_OBJ_FLAG_HIDDEN)) return;
    const settings_t *st = svc_settings();
    dt_t n = now_local();
    char b[64], hm[16];
    fmt_hm(hm, n.h * 60 + n.mi, st->h24);
    ui_set_text(s_bar_time, hm);
    snprintf(b, sizeof b, "%s %d %s", WDAY3[n.wday], n.d, MONTH3[n.m - 1]);
    ui_set_text(s_bar_date, b);
    next_prayer_t np = next_prayer();
    char cd[24];
    fmt_countdown(cd, np.secs_left);
    snprintf(b, sizeof b, "%s %s", PRAYER[np.idx], cd);
    ui_set_text(s_bar_pray, b);
    netstat_t ns;
    svc_netstat(&ns);
    ui_set_text(s_bar_wifi, ns.wifi_up || ns.eth_up ? (ns.eth_up ? IC_ETHERNET_PORT : IC_WIFI) : IC_WIFI_OFF);
    lv_obj_set_style_text_color(s_bar_wifi, lv_color_hex(ns.wifi_up || ns.eth_up ? C_MUTED : C_BAD), 0);
    lv_obj_align(s_bar_time, LV_ALIGN_RIGHT_MID, -PAD, 0);
    lv_obj_align_to(s_bar_date, s_bar_time, LV_ALIGN_OUT_LEFT_MID, -14, 0);
    lv_obj_align_to(s_bar_wifi, s_bar_date, LV_ALIGN_OUT_LEFT_MID, -18, 0);
    lv_obj_align_to(s_bar_pray, s_bar_wifi, LV_ALIGN_OUT_LEFT_MID, -18, 0);
    const air_t *a = svc_air();   // haze alert: a red pill until the air is better again
    if (st->aq_alert && a->valid && a->aqi >= st->aq_alert && s_app != &APP_AIR) {
        snprintf(b, sizeof b, T("Haze  AQI %d"), a->aqi);
        ui_set_text(s_bar_air, b);
        lv_obj_remove_flag(s_bar_air, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align_to(s_bar_air, s_bar_pray, LV_ALIGN_OUT_LEFT_MID, -18, 0);
    } else {
        lv_obj_add_flag(s_bar_air, LV_OBJ_FLAG_HIDDEN);
    }
}

static uint32_t s_last_night_check;

static void idle_tick(void) {
    // after 3 minutes without a touch: back to Today; at night: the night clock
    uint32_t idle = lv_display_get_inactive_time(NULL);
    if (idle < 180000 || lv_tick_get() - s_last_night_check < 5000) return;
    s_last_night_check = lv_tick_get();
    const settings_t *st = svc_settings();
    dt_t n = now_local();
    int t[PR_N];
    prayer_times(n.y, n.m, n.d, t);
    int now = n.h * 60 + n.mi;
    bool night = st->night_auto && (now >= t[PR_ISHA] + 60 || now < t[PR_FAJR] - 20);
    const app_t *want = night ? &APP_NIGHT : st->idle_photos ? &APP_PHOTO : &APP_HOME;
    // stay on screens someone is using from a distance (timer, Quran, a live match)
    if (s_app != want && s_app != &APP_FOCUS && s_app != &APP_QURAN && s_app != &APP_TENNIS && s_app != &APP_SETUP) ui_open(want);
}

void focus_poll(void);

static void shell_timer(lv_timer_t *t) {
    (void)t;
    focus_poll();
    alarm_poll();
    voice_t v;  // wake word heard on another screen: show the conversation
    svc_voice(&v);
    if (v.state == VOICE_LISTEN && s_app != &APP_VOICE) ui_open(&APP_VOICE);
    bar_tick();
    if (s_app && s_app->tick) s_app->tick();
    idle_tick();
}

int ui_body_h(void) { return s_body_h; }
const app_t *ui_current(void) { return s_app; }

void ui_open(const app_t *app) {
    s_app = app;
    if (s_body) lv_obj_delete(s_body);
    bool full = app->full;
    lv_obj_set_pos(s_main, full ? 0 : RAIL_W, 0);
    lv_obj_set_size(s_main, full ? SCR_W : BODY_W, SCR_H);
    if (full) lv_obj_add_flag(s_rail, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(s_rail, LV_OBJ_FLAG_HIDDEN);
    bool bar = !full && app != &APP_HOME;
    if (bar) {
        lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_bar_icon, app->icon);
        lv_obj_set_style_text_color(s_bar_icon, lv_color_hex(app->color), 0);
        lv_label_set_text(s_bar_title, T(app->name));
    } else {
        lv_obj_add_flag(s_bar, LV_OBJ_FLAG_HIDDEN);
    }
    int top = bar ? BAR_H : 0;
    s_body_h = SCR_H - top;
    s_body = ui_box(s_main, 0, top, full ? SCR_W : BODY_W, s_body_h);
    rail_paint();
    app->build(s_body);
    bar_tick();
    if (app->tick) app->tick();
}

// Language changed: swap the name tables, rebuild the rail and reopen the current app.
void ui_relang(void) {
    i18n_apply(svc_settings()->lang);
    lv_obj_delete(s_rail);
    build_rail(lv_screen_active());
    ui_open(s_app ? s_app : &APP_HOME);
}

void ui_start(void) {
    i18n_apply(svc_settings()->lang);
    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(scr, &font_m, 0);
    lv_obj_set_style_text_color(scr, lv_color_hex(C_TEXT), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    build_rail(scr);
    s_main = ui_box(scr, RAIL_W, 0, BODY_W, SCR_H);
    build_bar();
    lv_timer_create(shell_timer, 250, NULL);
    ui_open(svc_settings()->setup_done ? &APP_HOME : &APP_SETUP);   // first start: the setup wizard
}

// ---------- text entry popup (family board, ...) ----------
// An own button-matrix keyboard: only text labels, so it needs no symbol font.
typedef struct { void (*done)(const char *, void *); void *user; lv_obj_t *ta, *layer, *kb; int mode; } kb_t;

static const char *const KB_MAP[3][48] = {
    {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", N_("Del"), "\n",
     "a", "s", "d", "f", "g", "h", "j", "k", "l", N_("Done"), "\n",
     "Shift", "z", "x", "c", "v", "b", "n", "m", ",", ".", "?", "\n",
     "123", N_("Cancel"), " ", "-", "'", ""},
    {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", N_("Del"), "\n",
     "A", "S", "D", "F", "G", "H", "J", "K", "L", N_("Done"), "\n",
     "Shift", "Z", "X", "C", "V", "B", "N", "M", ",", ".", "!", "\n",
     "123", N_("Cancel"), " ", "-", "'", ""},
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", N_("Del"), "\n",
     "+", "-", "/", "*", "=", "%", "(", ")", ":", N_("Done"), "\n",
     "abc", "@", "#", "&", "_", "RM", ";", ",", ".", "?", "!", "\n",
     "abc", N_("Cancel"), " ", "-", "'", ""},
};
static const lv_buttonmatrix_ctrl_t KB_CTRL[] = {
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 6,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 7,
    6, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    3, 3, 10, 2, 2,
};

// KB_MAP with Del / Done / Cancel in the screen language (filled when the keyboard opens)
static const char *s_kb_map[3][48];
static bool kb_is(const char *t, const char *key) { return !strcmp(t, T(key)); }
static void kb_fill_map(void) {
    for (int m = 0; m < 3; m++)
        for (int i = 0; i < 48; i++) {
            const char *t = KB_MAP[m][i];
            s_kb_map[m][i] = t && (!strcmp(t, "Del") || !strcmp(t, "Done") || !strcmp(t, "Cancel")) ? T(t) : t;
        }
}

static void kb_close(kb_t *k) {
    lv_obj_delete_async(k->layer);
    lv_free(k);
}

static void kb_event(lv_event_t *e) {
    kb_t *k = lv_event_get_user_data(e);
    uint32_t id = lv_buttonmatrix_get_selected_button(k->kb);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const char *t = lv_buttonmatrix_get_button_text(k->kb, id);
    if (!t) return;
    if (kb_is(t, "Del")) lv_textarea_delete_char(k->ta);
    else if (!strcmp(t, "Shift")) k->mode = k->mode == 1 ? 0 : 1;
    else if (!strcmp(t, "123")) k->mode = 2;
    else if (!strcmp(t, "abc")) k->mode = 0;
    else if (kb_is(t, "Cancel")) { kb_close(k); return; }
    else if (kb_is(t, "Done")) {
        const char *s = lv_textarea_get_text(k->ta);
        if (s[0]) k->done(s, k->user);
        kb_close(k);
        return;
    } else {
        lv_textarea_add_text(k->ta, t);
        if (k->mode == 1) k->mode = 0;   // shift for one letter
    }
    lv_buttonmatrix_set_map(k->kb, s_kb_map[k->mode]);
    lv_buttonmatrix_set_ctrl_map(k->kb, KB_CTRL);
}

void ui_keyboard(const char *title, void (*done)(const char *, void *), void *user) {
    ui_keyboard_ex(title, "", 60, false, done, user);
}

void ui_keyboard_ex(const char *title, const char *initial, int max_len, bool secret,
                    void (*done)(const char *, void *), void *user) {
    kb_t *k = lv_malloc(sizeof *k);
    k->done = done;
    k->user = user;
    k->mode = initial && initial[0] ? 0 : 1;   // a new text starts with a capital letter
    k->layer = ui_box(lv_layer_top(), 0, 0, SCR_W, SCR_H);
    lv_obj_add_flag(k->layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(k->layer, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(k->layer, LV_OPA_80, 0);
    lv_obj_t *c = ui_card(k->layer, 112, 20, 800, 116);
    ui_text_at(c, 24, 12, &font_s, C_MUTED, title);
    k->ta = lv_textarea_create(c);
    lv_obj_set_pos(k->ta, 20, 40);
    lv_obj_set_size(k->ta, 760, 60);
    lv_textarea_set_one_line(k->ta, true);
    lv_textarea_set_max_length(k->ta, max_len > 0 && max_len < 200 ? max_len : 60);
    if (secret) lv_textarea_set_password_mode(k->ta, true);
    if (initial) lv_textarea_set_text(k->ta, initial);
    lv_obj_set_style_text_font(k->ta, &font_l, 0);
    lv_obj_set_style_bg_color(k->ta, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_text_color(k->ta, lv_color_hex(C_TEXT), 0);
    lv_obj_set_style_border_color(k->ta, lv_color_hex(A_FAMILY), 0);
    lv_obj_set_style_border_width(k->ta, 2, 0);
    lv_obj_set_style_radius(k->ta, 12, 0);
    lv_obj_add_state(k->ta, LV_STATE_FOCUSED);   // shows the cursor
    k->kb = lv_buttonmatrix_create(k->layer);
    lv_obj_set_size(k->kb, SCR_W - 16, 432);
    lv_obj_align(k->kb, LV_ALIGN_BOTTOM_MID, 0, -8);
    kb_fill_map();
    lv_buttonmatrix_set_map(k->kb, s_kb_map[k->mode]);
    lv_buttonmatrix_set_ctrl_map(k->kb, KB_CTRL);
    lv_obj_set_style_bg_opa(k->kb, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(k->kb, 0, 0);
    lv_obj_set_style_pad_all(k->kb, 4, 0);
    lv_obj_set_style_pad_gap(k->kb, 8, 0);
    lv_obj_set_style_text_font(k->kb, &font_l, LV_PART_ITEMS);
    lv_obj_set_style_text_color(k->kb, lv_color_hex(C_TEXT), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(k->kb, lv_color_hex(C_CARD2), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(k->kb, ui_mix(C_CARD2, A_FAMILY, 45), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(k->kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_radius(k->kb, 12, LV_PART_ITEMS);
    lv_obj_set_style_border_width(k->kb, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(k->kb, 0, LV_PART_ITEMS);
    lv_obj_add_event_cb(k->kb, kb_event, LV_EVENT_VALUE_CHANGED, k);
}
