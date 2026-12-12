// Settings — everything the display needs, set on the screen itself (no phone, no computer):
// Wi-Fi + phone access, location + holidays, prayer method, display + time, smart home, family + alerts, about.
// The Apps page (launcher grid) lives here too.
#include <stdio.h>
#include <string.h>
#include "ui.h"

#define VERSION "HomeDeck 0.4.0"
static lv_obj_t *s_root, *s_panel, *s_tabs[7];
static int s_sec;
static const char *SEC_NAME[7] = {N_("Wi-Fi + phone"), N_("Location + holidays"), N_("Prayer times"), N_("Display + language"),
                                  N_("Smart home"), N_("Family + alerts"), N_("About")};
static const char *SEC_ICON[7] = {IC_WIFI, IC_MAP_PIN, IC_MOSQUE, IC_SUN, IC_LIGHTBULB, IC_USERS, IC_STAR};

static void show(int sec);
static void redraw(void) { show(s_sec); }

// ---------- small building blocks ----------
static lv_obj_t *row(lv_obj_t *p, int y, const char *icon, const char *name, const char *value) {
    lv_obj_t *r = ui_box(p, 0, y, 610, 66);
    if (icon) ui_icon_at(r, 20, 20, &icon_22, A_SET, icon);
    ui_text_at(r, 56, 10, &font_m, C_TEXT, name);
    if (value) {
        lv_obj_t *v = ui_text_at(r, 56, 36, &font_s, C_MUTED, value);
        lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(v, 400, 20);
    }
    if (y > 0) {
        lv_obj_t *ln = ui_box(r, 20, 0, 570, 1);
        lv_obj_set_style_bg_color(ln, lv_color_hex(C_LINE), 0);
        lv_obj_set_style_bg_opa(ln, LV_OPA_COVER, 0);
    }
    return r;
}

static void stepper(lv_obj_t *r, const char *txt, lv_event_cb_t cb) {
    ui_button(r, 430, 11, 44, 44, IC_MINUS, NULL, A_SET, cb, (void *)(intptr_t)-1);
    lv_obj_t *l = ui_label(r, &font_l, C_TEXT, txt);
    lv_obj_set_width(l, 70);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, 476, 18);
    ui_button(r, 548, 11, 44, 44, IC_PLUS, NULL, A_SET, cb, (void *)(intptr_t)1);
}

static lv_obj_t *chip(lv_obj_t *p, int x, int y, const char *txt, bool on, lv_event_cb_t cb, int v) {
    lv_obj_t *c = ui_pill(p, x, y, txt, A_SET, on ? C_TEXT : C_MUTED);
    lv_obj_set_style_text_font(c, &font_m, 0);
    lv_obj_set_style_pad_hor(c, 16, 0);
    lv_obj_set_style_pad_ver(c, 8, 0);
    lv_obj_set_style_bg_color(c, on ? ui_mix(C_CARD, A_PRAY, 45) : ui_mix(C_CARD, A_SET, 12), 0);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(c, 6);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, (void *)(intptr_t)v);
    return c;
}

static void save_redraw(void) {
    svc_settings_save();
    redraw();
}

static void flip(lv_event_t *e) {
    bool *b = lv_event_get_user_data(e);
    *b = !*b;
    svc_settings_save();
}

static lv_obj_t *qr(lv_obj_t *p, int x, int y, int size, const char *text) {
    lv_obj_t *bg = ui_box(p, x, y, size + 16, size + 16);
    lv_obj_set_style_bg_color(bg, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(bg, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bg, 10, 0);
    lv_obj_t *q = lv_qrcode_create(bg);
    lv_qrcode_set_size(q, size);
    lv_qrcode_set_dark_color(q, lv_color_hex(0x0B0E13));
    lv_qrcode_set_light_color(q, lv_color_white());
    lv_obj_center(q);
    lv_qrcode_update(q, text, strlen(text));
    return bg;
}

// ---------- 0: Wi-Fi + phone ----------
static char s_pick_ssid[33];
static void pass_done(const char *pw, void *u) {
    (void)u;
    svc_wifi_connect(s_pick_ssid, pw);
    redraw();
}
static void ap_click(lv_event_t *e) {
    const wifi_ap_t *ap = lv_event_get_user_data(e);
    snprintf(s_pick_ssid, sizeof s_pick_ssid, "%s", ap->ssid);
    if (!ap->secure) { pass_done("", NULL); return; }
    char t[64];
    snprintf(t, sizeof t, T("Password for %s"), ap->ssid);
    ui_keyboard_ex(t, "", 63, true, pass_done, NULL);
}
static void rescan(lv_event_t *e) { (void)e; redraw(); }
static void hotspot_toggle(lv_event_t *e) {
    netstat_t n;
    svc_netstat(&n);
    svc_hotspot(!n.ap_on);
    (void)e;
    redraw();
}

void wifi_list(lv_obj_t *p, int x, int y, int w, int h) {   // also used by the setup wizard
    static wifi_ap_t ap[16];
    int n = svc_wifi_scan(ap, 16);
    lv_obj_t *l = ui_box(p, x, y, w, h);
    lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(l, 6, 0);
    if (!n) ui_text_at(l, 8, 8, &font_m, C_MUTED, T("Looking for networks..."));
    const settings_t *s = svc_settings();
    for (int i = 0; i < n; i++) {
        lv_obj_t *r = ui_box(l, 0, 0, w - 8, 52);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(r, 12, 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        bool cur = !strcmp(ap[i].ssid, s->wifi_ssid);
        lv_obj_set_style_bg_color(r, cur ? ui_mix(C_CARD2, A_PRAY, 25) : lv_color_hex(C_CARD2), 0);
        lv_obj_set_style_bg_color(r, ui_mix(C_CARD2, A_SET, 35), LV_STATE_PRESSED);
        ui_icon_at(r, 14, 14, &icon_22, ap[i].rssi > -60 ? C_GOOD : ap[i].rssi > -72 ? C_WARN : C_BAD, IC_WIFI);
        lv_obj_t *t = ui_text_at(r, 50, 13, &font_m, C_TEXT, ap[i].ssid);
        lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(t, w - 160);
        if (ap[i].secure) ui_icon_at(r, w - 52, 14, &icon_22, C_DIM, IC_LOCK);
        if (cur) {
            lv_obj_t *c = ui_label(r, &font_s, A_PRAY, svc_wifi_state() == WIFI_CONNECTED ? T("connected") :
                                                       svc_wifi_state() == WIFI_CONNECTING ? T("connecting") : T("saved"));
            lv_obj_align(c, LV_ALIGN_RIGHT_MID, -64, 0);
        }
        lv_obj_add_event_cb(r, ap_click, LV_EVENT_CLICKED, &ap[i]);
    }
}

static void sec_wifi(lv_obj_t *p) {
    netstat_t n;
    svc_netstat(&n);
    const settings_t *s = svc_settings();
    char b[128];
    int st = svc_wifi_state();
    snprintf(b, sizeof b, "%s", st == WIFI_CONNECTED ? s->wifi_ssid : st == WIFI_CONNECTING ? T("Connecting...") :
                                st == WIFI_FAILED ? T("Could not connect: check the password") : T("Not connected"));
    ui_icon_at(p, 20, 18, &icon_22, st == WIFI_CONNECTED ? C_GOOD : C_MUTED, st == WIFI_CONNECTED ? IC_WIFI : IC_WIFI_OFF);
    ui_text_at(p, 56, 14, &font_m, C_TEXT, b);
    if (n.ip[0]) {
        snprintf(b, sizeof b, "%s  \xC2\xB7  %d dBm", n.ip, n.rssi);
        ui_text_at(p, 56, 40, &font_s, C_MUTED, b);
    }
    ui_button(p, 470, 12, 124, 44, IC_ROTATE_CCW, T("Scan"), A_SET, rescan, NULL);
    wifi_list(p, 16, 70, 578, 192);
    // phone access: optional. The display works without it.
    lv_obj_t *c = ui_box(p, 16, 274, 578, 212);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c, 14, 0);
    ui_text_at(c, 16, 12, &font_m, C_TEXT, T("Phone page (optional)"));
    lv_obj_t *t = ui_text_at(c, 16, 40, &font_s, C_MUTED,
                             T("Type long things (Home Assistant token), add family notes, upload photos. Scan the code with a phone on the same Wi-Fi."));
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(t, 380);
    ui_text_at(c, 16, 108, &font_s, C_TEXT, T("Phone page on"));
    ui_toggle(c, 320, 100, s->phone_access, A_SET, flip, &svc_settings()->phone_access);
    ui_text_at(c, 16, 156, &font_s, C_TEXT, n.ap_on ? T("Own hotspot on") : T("Own hotspot (no Wi-Fi needed)"));
    lv_obj_t *tg = ui_toggle(c, 320, 148, n.ap_on, A_SET, NULL, NULL);
    lv_obj_add_event_cb(tg, hotspot_toggle, LV_EVENT_CLICKED, NULL);
    if (n.ap_on) {
        snprintf(b, sizeof b, T("%s  \xC2\xB7  password %s  \xC2\xB7  then http://%s/"), n.ap_ssid, n.ap_pass, n.ap_ip);
        ui_text_at(c, 16, 186, &font_s, C_MUTED, b);
        snprintf(b, sizeof b, "WIFI:T:WPA;S:%s;P:%s;;", n.ap_ssid, n.ap_pass);   // phone joins by scanning
        qr(c, 414, 22, 150, b);
    } else if (n.ip[0] && s->phone_access) {
        snprintf(b, sizeof b, "http://%s/", n.ip);
        qr(c, 414, 22, 150, b);
        ui_text_at(c, 16, 186, &font_s, C_MUTED, b);
    }
}

// ---------- 1: location + holidays ----------
static void country_click(lv_event_t *e) {
    int c = (int)(intptr_t)lv_event_get_user_data(e);
    settings_t *s = svc_settings();
    if (s->country == c) return;
    for (int i = 0; i < CITY_N; i++)   // the first city of that country (its capital)
        if (CITIES[i].country == c) { apply_city(i); break; }
    save_redraw();
}
static void city_click(lv_event_t *e) {
    apply_city((int)(intptr_t)lv_event_get_user_data(e));
    save_redraw();
}

void city_grid(lv_obj_t *p, int x, int y, int w, int h) {   // also used by the setup wizard
    const settings_t *s = svc_settings();
    lv_obj_t *l = ui_box(p, x, y, w, h);
    lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(l, 8, 0);
    lv_obj_set_style_pad_column(l, 8, 0);
    int cw = (w - 24) / 3;
    lv_obj_t *sel = NULL;
    for (int i = 0; i < CITY_N; i++) {
        if (CITIES[i].country != s->country) continue;
        bool on = !strcmp(CITIES[i].name, s->city);
        lv_obj_t *c = ui_box(l, 0, 0, cw, 58);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(c, 12, 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(c, on ? ui_mix(C_CARD2, A_PRAY, 40) : lv_color_hex(C_CARD2), 0);
        lv_obj_set_style_bg_color(c, ui_mix(C_CARD2, A_SET, 35), LV_STATE_PRESSED);
        ui_text_at(c, 12, 6, &font_m, C_TEXT, CITIES[i].name);
        char b[40];
        if (CITIES[i].country == COUNTRY_MY) snprintf(b, sizeof b, "%s", MY_STATE[CITIES[i].state]);
        else snprintf(b, sizeof b, "%s", CITIES[i].tz_min == 420 ? "WIB" : CITIES[i].tz_min == 480 ? "WITA" : "WIT");
        ui_text_at(c, 12, 32, &font_s, C_MUTED, b);
        lv_obj_add_event_cb(c, city_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        if (on) sel = c;
    }
    if (sel) lv_obj_scroll_to_view(sel, LV_ANIM_OFF);
}

static void sec_location(lv_obj_t *p) {
    const settings_t *s = svc_settings();
    ui_text_at(p, 20, 18, &font_s, C_MUTED, T("COUNTRY"));
    chip(p, 110, 10, COUNTRY[0], s->country == COUNTRY_MY, country_click, COUNTRY_MY);
    chip(p, 240, 10, COUNTRY[1], s->country == COUNTRY_ID, country_click, COUNTRY_ID);
    char b[160];
    snprintf(b, sizeof b, T("Holidays: %s   \xC2\xB7   UTC%+d   \xC2\xB7   %.3f, %.3f"), region_name(), s->tz_min / 60, s->lat, s->lon);
    ui_text_at(p, 20, 60, &font_s, C_TEXT, b);
    city_grid(p, 16, 90, 578, 340);
    snprintf(b, sizeof b, T("Built in: Malaysia %d-%d with state holidays, Indonesia %d-%d.\nLater years: downloaded when online, otherwise estimated."),
             HOLIDAYS[0].y, HOLIDAY_LAST_YEAR[0], HOLIDAYS[0].y, HOLIDAY_LAST_YEAR[1]);
    lv_obj_t *t = ui_text_at(p, 20, 444, &font_s, C_DIM, b);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(t, 570);
}

// ---------- 2: prayer ----------
static void method_click(lv_event_t *e) { apply_method((int)(intptr_t)lv_event_get_user_data(e)); save_redraw(); }
static void asr_click(lv_event_t *e) { svc_settings()->asr_factor = (int)(intptr_t)lv_event_get_user_data(e); save_redraw(); }
static void ihtiyat_step(lv_event_t *e) {
    settings_t *s = svc_settings();
    s->ihtiyat_min += (int)(intptr_t)lv_event_get_user_data(e);
    if (s->ihtiyat_min < 0) s->ihtiyat_min = 0;
    if (s->ihtiyat_min > 5) s->ihtiyat_min = 5;
    save_redraw();
}
static void hijri_step(lv_event_t *e) {
    settings_t *s = svc_settings();
    s->hijri_adj += (int)(intptr_t)lv_event_get_user_data(e);
    if (s->hijri_adj < -2) s->hijri_adj = -2;
    if (s->hijri_adj > 2) s->hijri_adj = 2;
    save_redraw();
}

// which way the screen faces: the compass heading of someone looking at it (read on a phone's compass)
static void dir_step(lv_event_t *e) {
    settings_t *s = svc_settings();
    int d = s->screen_dir < 0 ? 0 : s->screen_dir;
    s->screen_dir = ((d + 5 * (int)(intptr_t)lv_event_get_user_data(e)) % 360 + 360) % 360;
    save_redraw();
}
static void dir_pick(lv_event_t *e) {
    svc_settings()->screen_dir = (int)(intptr_t)lv_event_get_user_data(e);
    save_redraw();
}

static void sec_prayer(lv_obj_t *p) {
    const settings_t *s = svc_settings();
    ui_text_at(p, 20, 18, &font_s, C_MUTED, T("METHOD"));
    for (int i = 0, x = 110; i < PRAYER_METHOD_N; i++) {
        lv_obj_t *c = chip(p, x, 10, PRAYER_METHOD[i].name, s->prayer_method == i, method_click, i);
        lv_obj_update_layout(c);
        x += lv_obj_get_width(c) + 10;
    }
    char b[64];
    snprintf(b, sizeof b, "%s  \xC2\xB7  %s", PRAYER_METHOD[s->prayer_method].note, s->city);
    ui_text_at(p, 110, 58, &font_s, C_MUTED, b);
    lv_obj_t *r = row(p, 96, IC_SUN, T("Asr"), T("shadow length"));
    chip(r, 380, 14, "Shafi'i", s->asr_factor == 1, asr_click, 1);
    chip(r, 492, 14, "Hanafi", s->asr_factor == 2, asr_click, 2);
    snprintf(b, sizeof b, "%d", s->ihtiyat_min);
    r = row(p, 162, IC_TIMER, T("Safety minutes"), T("added to each time (ihtiyat)"));
    stepper(r, b, ihtiyat_step);
    snprintf(b, sizeof b, "%+d", s->hijri_adj);
    r = row(p, 228, IC_MOON_STAR, T("Hijri correction"), T("days, after the moon sighting"));
    stepper(r, b, hijri_step);
    if (s->screen_dir >= 0) snprintf(b, sizeof b, "%d\xC2\xB0", s->screen_dir);
    else snprintf(b, sizeof b, "-");
    r = row(p, 294, IC_COMPASS, T("Screen direction"), T("facing the screen, read a phone compass"));
    stepper(r, b, dir_step);
    static const char *const D8[] = {N_("N"), N_("NE"), N_("E"), N_("SE"), N_("S"), N_("SW"), N_("W"), N_("NW")};
    for (int i = 0, x = 56; i <= 8; i++) {   // quick picks, then +/- 5 degrees; Off = north-up compass
        int v = i < 8 ? i * 45 : -1;
        lv_obj_t *c = ui_pill(p, x, 362, i < 8 ? T(D8[i]) : T("Off"), A_SET, s->screen_dir == v ? C_TEXT : C_MUTED);
        lv_obj_set_style_pad_ver(c, 6, 0);
        lv_obj_set_style_bg_color(c, s->screen_dir == v ? ui_mix(C_CARD, A_PRAY, 45) : ui_mix(C_CARD, A_SET, 12), 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(c, 4);
        lv_obj_add_event_cb(c, dir_pick, LV_EVENT_CLICKED, (void *)(intptr_t)v);
        lv_obj_update_layout(c);
        x += lv_obj_get_width(c) + 8;
    }
    int t[PR_N];
    dt_t n = now_local();
    prayer_times(n.y, n.m, n.d, t);
    lv_obj_t *c = ui_box(p, 16, 412, 578, 84);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c, 14, 0);
    char hm[16];
    for (int i = 0; i < PR_N; i++) {
        ui_text_at(c, 14 + i * 94, 10, &font_s, C_MUTED, PRAYER[i]);
        fmt_hm(hm, t[i], true);
        ui_text_at(c, 14 + i * 94, 36, &font_l, C_TEXT, hm);
    }
}

// ---------- 3: display + time ----------
static void bright(lv_event_t *e) {
    svc_settings()->brightness = lv_slider_get_value(lv_event_get_target(e));
    svc_settings_save();
}
static void time_step(lv_event_t *e) {
    int sec = (int)(intptr_t)lv_event_get_user_data(e);
    svc_set_time(svc_now() + sec);
    redraw();
}

// language: redraw everything after the click has finished (the button itself is rebuilt)
static void relang_later(void *u) { (void)u; ui_relang(); settings_open_section(3); }
static void set_lang(lv_event_t *e) {
    settings_t *s = svc_settings();
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    if (s->lang == v) return;
    s->lang = v;
    svc_settings_save();
    lv_async_call(relang_later, NULL);
}

static void sec_display(lv_obj_t *p) {
    settings_t *s = svc_settings();
    lv_obj_t *r = row(p, 0, IC_CLOCK, T("24-hour clock"), NULL);
    ui_toggle(r, 530, 16, s->h24, A_PRAY, flip, &s->h24);
    r = row(p, 66, IC_MOON, T("Night clock"), T("stand-by clock after Isyak until Subuh"));
    ui_toggle(r, 530, 16, s->night_auto, A_PRAY, flip, &s->night_auto);
    r = row(p, 132, IC_IMAGES, T("Photos when idle"), T("instead of Today, after 3 minutes"));
    ui_toggle(r, 530, 16, s->idle_photos, A_PRAY, flip, &s->idle_photos);
    r = row(p, 198, IC_SUN, T("Brightness"), NULL);
    lv_obj_t *sl = lv_slider_create(r);
    lv_obj_set_pos(sl, 330, 28);
    lv_obj_set_size(sl, 250, 12);
    lv_slider_set_range(sl, 5, 100);
    lv_slider_set_value(sl, s->brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_color(sl, lv_color_hex(A_CLOCK), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, lv_color_white(), LV_PART_KNOB);
    lv_obj_add_event_cb(sl, bright, LV_EVENT_VALUE_CHANGED, NULL);
    // time: from the internet (NTP) when there is one, else set here
    dt_t n = now_local();
    char b[96];
    snprintf(b, sizeof b, "%s %d %s %d, %02d:%02d", WDAY3[n.wday], n.d, MONTH3[n.m - 1], n.y, n.h, n.mi);
    netstat_t ns;
    svc_netstat(&ns);
    r = row(p, 264, IC_GLOBE, T("Language"), NULL);
    // each language is named in itself, so these two are never translated (no line in tools/lang)
    chip(r, 250, 13, "English", s->lang == LANG_EN, set_lang, LANG_EN);
    chip(r, 380, 13, "Bahasa Indonesia", s->lang == LANG_ID, set_lang, LANG_ID);
    r = row(p, 330, IC_ALARM_CLOCK, b, ns.wifi_up ? T("set from the internet (NTP)") : T("no internet: set it here, it is lost after a power cut"));
    static const struct { const char *t; int s; } STEP[6] = {{N_("-1 d"), -86400}, {N_("+1 d"), 86400}, {N_("-1 h"), -3600},
                                                             {N_("+1 h"), 3600}, {N_("-1 m"), -60}, {N_("+1 m"), 60}};
    lv_obj_t *tb = ui_box(p, 16, 400, 578, 56);
    for (int i = 0; i < 6; i++) ui_button(tb, i * 96, 4, 88, 48, NULL, STEP[i].t, A_SET, time_step, (void *)(intptr_t)STEP[i].s);
}

// ---------- 4: smart home ----------
static void ha_url_done(const char *t, void *u) { (void)u; snprintf(svc_settings()->ha_url, sizeof svc_settings()->ha_url, "%s", t); save_redraw(); }
static void ha_tok_done(const char *t, void *u) { (void)u; snprintf(svc_settings()->ha_token, sizeof svc_settings()->ha_token, "%s", t); save_redraw(); }
static void ha_url_click(lv_event_t *e) { (void)e; ui_keyboard_ex(T("Home Assistant address, e.g. http://192.168.0.30:8123"), svc_settings()->ha_url, 95, false, ha_url_done, NULL); }
static void ha_tok_click(lv_event_t *e) { (void)e; ui_keyboard_ex(T("Long-lived access token (easier from the phone page)"), "", 199, true, ha_tok_done, NULL); }

static void watch_add_done(const char *t, void *u) {
    (void)u;
    settings_t *s = svc_settings();
    if (!strchr(t, '=') || !strchr(t, ':')) return;
    size_t l = strlen(s->watch);
    if (l + strlen(t) + 2 >= sizeof s->watch) return;
    snprintf(s->watch + l, sizeof s->watch - l, "%s%s", l ? ";" : "", t);
    save_redraw();
}
static void watch_add(lv_event_t *e) { (void)e; ui_keyboard_ex(T("Name=host:port, e.g. NAS=192.168.0.20:5000"), "", 60, false, watch_add_done, NULL); }
static void watch_del(lv_event_t *e) {
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    settings_t *s = svc_settings();
    char out[sizeof s->watch] = "", tmp[sizeof s->watch];
    snprintf(tmp, sizeof tmp, "%s", s->watch);
    int i = 0;
    for (char *it = strtok(tmp, ";"); it; it = strtok(NULL, ";"), i++)
        if (i != k) {
            size_t l = strlen(out);
            snprintf(out + l, sizeof out - l, "%s%s", l ? ";" : "", it);
        }
    snprintf(s->watch, sizeof s->watch, "%s", out);
    save_redraw();
}

static void sec_home(lv_obj_t *p) {
    const settings_t *s = svc_settings();
    lv_obj_t *r = row(p, 0, IC_LIGHTBULB, T("Home Assistant address"), s->ha_url[0] ? s->ha_url : T("not set"));
    ui_button(r, 500, 11, 92, 44, NULL, T("Edit"), A_SET, ha_url_click, NULL);
    r = row(p, 66, IC_LOCK, T("Access token"), s->ha_token[0] ? T("saved") : T("not set"));
    ui_button(r, 500, 11, 92, 44, NULL, T("Edit"), A_SET, ha_tok_click, NULL);
    ui_text_at(p, 20, 146, &font_s, C_MUTED, T("NETWORK WATCH (TCP CHECK EVERY 30 S)"));
    char tmp[sizeof s->watch];
    snprintf(tmp, sizeof tmp, "%s", s->watch);
    int i = 0, y = 174;
    for (char *it = strtok(tmp, ";"); it && i < 6; it = strtok(NULL, ";"), i++, y += 50) {
        lv_obj_t *w = ui_box(p, 16, y, 578, 44);
        lv_obj_set_style_bg_color(w, lv_color_hex(C_CARD2), 0);
        lv_obj_set_style_bg_opa(w, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(w, 12, 0);
        ui_icon_at(w, 12, 11, &icon_22, A_NET, IC_SERVER);
        char *eq = strchr(it, '=');
        if (eq) *eq = 0;
        ui_text_at(w, 48, 11, &font_m, C_TEXT, it);
        if (eq) ui_text_at(w, 250, 13, &font_s, C_MUTED, eq + 1);
        ui_button(w, 530, 4, 40, 36, IC_X, NULL, C_MUTED, watch_del, (void *)(intptr_t)i);
    }
    if (i < 6) ui_button(p, 16, y + 4, 200, 44, IC_PLUS, T("Add a host"), A_SET, watch_add, NULL);
}

// ---------- 5: family + alerts ----------
static void fam_done(const char *t, void *u) {
    int i = (int)(intptr_t)u;
    snprintf(svc_settings()->family[i], 16, "%s", t);
    save_redraw();
}
static void fam_click(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    ui_keyboard_ex(T("Name (empty slot = not used)"), svc_settings()->family[i], 15, false, fam_done, (void *)(intptr_t)i);
}
static void aq_step(lv_event_t *e) {
    static const int L[4] = {0, 100, 150, 200};
    settings_t *s = svc_settings();
    int k = 0;
    while (k < 3 && L[k] != s->aq_alert) k++;
    k += (int)(intptr_t)lv_event_get_user_data(e);
    s->aq_alert = L[k < 0 ? 0 : k > 3 ? 3 : k];
    save_redraw();
}

// school picker: a list over the page; up to SCHOOL_SLOTS schools, tap to add or remove
static void school_pick(lv_event_t *e);
static void school_toggle(lv_event_t *e) {
    settings_t *s = svc_settings();
    const char *v = lv_event_get_user_data(e);
    int at = -1, free_slot = -1;
    for (int i = 0; i < SCHOOL_SLOTS; i++) {
        if (s->school[i][0] && !strcmp(s->school[i], v)) at = i;
        if (!s->school[i][0] && free_slot < 0) free_slot = i;
    }
    if (!v[0]) memset(s->school, 0, sizeof s->school);        // Off: none
    else if (at >= 0) {                                       // chosen: remove, keep the order of the rest
        memmove(s->school[at], s->school[at + 1], (SCHOOL_SLOTS - at - 1) * sizeof s->school[0]);
        memset(s->school[SCHOOL_SLOTS - 1], 0, sizeof s->school[0]);
    } else if (free_slot >= 0) snprintf(s->school[free_slot], sizeof s->school[0], "%s", v);
    svc_settings_save();
    lv_obj_clean(lv_layer_top());
    school_pick(NULL);   // draw the list again with the new marks
}
static void school_close(lv_event_t *e) {
    (void)e;
    lv_obj_clean(lv_layer_top());
    redraw();
}

// v = the school id (kept in the settings); "" = Off. It must outlive the list (ids of the school list do).
static lv_obj_t *school_item(lv_obj_t *l, const char *v, const char *name, const char *note) {
    const settings_t *s = svc_settings();
    int slot = -1, k = 0;
    for (int i = 0; i < SCHOOL_SLOTS; i++)
        if (s->school[i][0]) { if (!strcmp(s->school[i], v)) slot = k; k++; }
    bool on = v[0] ? slot >= 0 : k == 0;
    lv_obj_t *r = ui_box(l, 0, 0, 560, 62);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(r, 12, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, on ? ui_mix(C_CARD2, v[0] ? school_color(slot) : A_SET, 28) : lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_color(r, ui_mix(C_CARD2, A_SET, 35), LV_STATE_PRESSED);
    ui_text_at(r, 16, 8, &font_m, C_TEXT, name);
    lv_obj_t *t = ui_text_at(r, 16, 34, &font_s, C_MUTED, note);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(t, 480, 20);
    if (on && v[0]) {   // its colour in Calendar and Today
        lv_obj_t *dot = ui_box(r, 520, 21, 20, 20);
        lv_obj_set_style_radius(dot, 10, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(school_color(slot)), 0);
    }
    lv_obj_add_event_cb(r, school_toggle, LV_EVENT_CLICKED, (void *)v);
    return on && v[0] ? r : NULL;
}

void settings_school_picker(void) { school_pick(NULL); }   // simulator screenshots
static void school_pick(lv_event_t *e) {
    (void)e;
    const settings_t *s = svc_settings();
    lv_obj_t *top = lv_layer_top();
    lv_obj_t *dim = ui_box(top, 0, 0, SCR_W, SCR_H);
    lv_obj_add_flag(dim, LV_OBJ_FLAG_CLICKABLE);   // a tap beside the list closes it
    lv_obj_add_event_cb(dim, school_close, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(dim, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(dim, LV_OPA_60, 0);
    lv_obj_t *c = ui_card(top, 212, 30, 600, 540);
    ui_text_at(c, 20, 16, &font_l, C_TEXT, T("School holidays"));
    char b[96];
    int n = school_count();
    snprintf(b, sizeof b, n == SCHOOL_SLOTS ? T("%d of %d chosen: tap one to remove it") : T("Tap to choose, up to %d schools (%d chosen)"),
             n == SCHOOL_SLOTS ? n : SCHOOL_SLOTS, n == SCHOOL_SLOTS ? SCHOOL_SLOTS : n);
    ui_text_at(c, 20, 50, &font_s, C_MUTED, b);
    ui_button(c, 466, 12, 114, 44, IC_CHECK, T("Done"), A_PRAY, school_close, NULL);
    lv_obj_t *l = ui_box(c, 20, 80, 566, 444);
    lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(l, LV_DIR_VER);
    lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(l, 6, 0);
    school_item(l, "", T("Off"), T("Public holidays only"));
    char note[128];
    lv_obj_t *first = NULL, *r;
    const school_t *sl;
    int sn = school_list(&sl);
    for (int pass = 0; pass < 2; pass++)   // this country's schools first, then the other country's
        for (int i = 0; i < sn; i++) {
            if ((sl[i].country == s->country) != (pass == 0)) continue;
            snprintf(note, sizeof note, "%s  \xC2\xB7  %s", sl[i].place, sl[i].note);
            r = school_item(l, sl[i].id, sl[i].name, note);
            if (r) first = r;
        }
    r = school_item(l, SCHOOL_OWN, T("Own school dates"), T("Typed on the phone page (Settings > School dates): any school, any year"));
    if (r) first = r;
    if (first) {   // show the chosen ones (scrolled to the last of them)
        lv_obj_update_layout(l);
        lv_obj_scroll_to_view(first, LV_ANIM_OFF);
    }
}

static void sec_family(lv_obj_t *p) {
    settings_t *s = svc_settings();
    ui_text_at(p, 20, 14, &font_s, C_MUTED, T("FAMILY BOARD MEMBERS (TAP TO RENAME)"));
    for (int i = 0; i < 4; i++) {
        lv_obj_t *c = ui_button(p, 16 + (i % 2) * 292, 42 + (i / 2) * 60, 284, 52, IC_USERS,
                                s->family[i][0] ? s->family[i] : T("(empty)"), A_FAMILY, fam_click, (void *)(intptr_t)i);
        lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_left(c, 16, 0);
    }
    char b[16];
    if (s->aq_alert) snprintf(b, sizeof b, "%d", s->aq_alert);
    else snprintf(b, sizeof b, "%s", T("Off"));
    lv_obj_t *r = row(p, 180, IC_WIND, T("Haze alert"), T("chime + red banner from this US AQI"));
    stepper(r, b, aq_step);
    r = row(p, 246, IC_MIC, T("Voice commands"), T("wake word, engine and Google key: in the Voice app"));
    ui_toggle(r, 530, 16, s->voice_on, A_PRAY, flip, &s->voice_on);
    char sub[96] = "";
    int ns = school_count();
    for (int i = 0; i < ns; i++) {
        int len = (int)strlen(sub);
        snprintf(sub + len, sizeof sub - len, "%s%s", i ? ", " : "", ns == 1 ? school_name(i) : school_short(i));
    }
    if (!ns) snprintf(sub, sizeof sub, "%s", T("off  \xC2\xB7  shown in Calendar and Today"));
    r = row(p, 312, IC_BOOK_OPEN, T("School holidays"), sub);
    ui_button(r, 470, 11, 122, 44, NULL, T("Choose"), A_SET, school_pick, NULL);
}

// ---------- 6: about ----------
static void rerun(lv_event_t *e) {
    (void)e;
    svc_settings()->setup_done = false;
    svc_settings_save();
    ui_open(&APP_SETUP);
}

static void sec_about(lv_obj_t *p) {
    netstat_t n;
    svc_netstat(&n);
    char b[128];
    row(p, 0, IC_STAR, VERSION, T("LVGL 9.6  \xC2\xB7  ESP-IDF 6.1  \xC2\xB7  runs on its own"));
    row(p, 66, IC_CPU, "Guition JC1060F570C", "ESP32-S31, 16 MB flash, 16 MB PSRAM, 7\" 1024 x 600");
    snprintf(b, sizeof b, T("%.1f of %.0f MB PSRAM free  \xC2\xB7  up %ud %uh"), n.psram_free / 1048576.0, n.psram_total / 1048576.0,
             (unsigned)(n.uptime_s / 86400), (unsigned)(n.uptime_s / 3600 % 24));
    row(p, 132, IC_ACTIVITY, T("Memory"), b);
    snprintf(b, sizeof b, T("built in: Malaysia to %d, Indonesia to %d"), HOLIDAY_LAST_YEAR[0], HOLIDAY_LAST_YEAR[1]);
    row(p, 198, IC_CALENDAR_DAYS, T("Public holidays"), b);
    const school_t *sl;
    int sn = school_list(&sl);
    const char *upd = svc_schools_updated();
    snprintf(b, sizeof b, T("%d schools  \xC2\xB7  %s %s"), sn, upd ? T("from GitHub, updated") : T("built in,"), upd ? upd : SCHOOLS_BUILTIN_DATE);
    row(p, 264, IC_CALENDAR_DAYS, T("School holiday list"), b);
    lv_obj_t *r = row(p, 330, IC_ROTATE_CCW, T("Setup wizard"), T("country, city, Wi-Fi, time: again from the start"));
    ui_button(r, 470, 11, 122, 44, NULL, T("Run again"), A_SET, rerun, NULL);
}

// ---------- frame ----------
static void tab_click(lv_event_t *e) { show((int)(intptr_t)lv_event_get_user_data(e)); }

static void show(int sec) {
    s_sec = sec;
    for (int i = 0; i < 7; i++) {
        bool on = i == sec;
        lv_obj_set_style_bg_color(s_tabs[i], on ? ui_mix(C_CARD, A_SET, 22) : lv_color_hex(C_CARD), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_tabs[i], 0), lv_color_hex(on ? C_TEXT : C_MUTED), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(s_tabs[i], 1), lv_color_hex(on ? C_TEXT : C_MUTED), 0);
    }
    lv_obj_clean(s_panel);
    switch (sec) {
        case 0: sec_wifi(s_panel); break;
        case 1: sec_location(s_panel); break;
        case 2: sec_prayer(s_panel); break;
        case 3: sec_display(s_panel); break;
        case 4: sec_home(s_panel); break;
        case 5: sec_family(s_panel); break;
        default: sec_about(s_panel); break;
    }
}

static void build(lv_obj_t *body) {
    s_root = body;
    lv_obj_t *l = ui_card(body, 24, 8, 266, ui_body_h() - 16);
    for (int i = 0; i < 7; i++) {
        lv_obj_t *t = ui_box(l, 8, 8 + i * 72, 250, 64);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(t, 14, 0);
        lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
        ui_icon_at(t, 14, 20, &icon_22, C_MUTED, SEC_ICON[i]);
        ui_text_at(t, 48, 19, &font_m, C_MUTED, SEC_NAME[i]);
        lv_obj_add_event_cb(t, tab_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_tabs[i] = t;
    }
    s_panel = ui_card(body, 302, 8, 610, ui_body_h() - 16);
    show(s_sec);
}

static void tick(void) {   // Wi-Fi state changes while the page is open
    static int last = -1;
    static uint32_t t;
    if (s_sec != 0 || lv_tick_get() - t < 2000 || lv_obj_get_child_count(lv_layer_top())) return;
    t = lv_tick_get();
    static int last_n = -1;
    int st = svc_wifi_state(), n = svc_wifi_scan(NULL, 0);   // a scan finished, or the state changed
    if ((st != last && last >= 0) || (n != last_n && last_n >= 0)) redraw();
    last = st;
    last_n = n;
}

void settings_open_section(int sec) {
    s_sec = sec;
    ui_open(&APP_SET);
}

const app_t APP_SET = {"settings", N_("Settings"), IC_SETTINGS, N_("Wi-Fi, location + holidays, prayer method, screen, smart home"),
                       A_SET, build, tick, false, false};

// ---------- Apps (launcher) ----------
static void launch(lv_event_t *e) { ui_open((const app_t *)lv_event_get_user_data(e)); }

static void apps_build(lv_obj_t *body) {
    for (int i = 0; i < APP_COUNT; i++) {
        const app_t *a = APPS[i];
        int col = i % 5, row = i / 5;
        lv_obj_t *t = ui_card(body, 24 + col * 180, 8 + row * 130, 170, 120);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(t, ui_mix(C_CARD, a->color, 14), LV_STATE_PRESSED);
        lv_obj_add_event_cb(t, launch, LV_EVENT_CLICKED, (void *)a);
        lv_obj_t *ib = ui_box(t, 14, 14, 52, 52);
        lv_obj_set_style_radius(ib, 14, 0);
        lv_obj_set_style_bg_color(ib, ui_mix(C_CARD, a->color, 22), 0);
        lv_obj_set_style_bg_opa(ib, LV_OPA_COVER, 0);
        lv_obj_center(ui_label(ib, &icon_32, a->color, a->icon));
        lv_obj_t *nm = ui_text_at(t, 14, 78, &font_m, C_TEXT, a->name);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(nm, 146);
    }
}

const app_t APP_APPS = {"apps", N_("All apps"), IC_LAYOUT_GRID, "", A_HOME, apps_build, NULL, false, true};
