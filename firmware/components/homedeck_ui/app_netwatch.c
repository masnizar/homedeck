// Network watch — routers, NAS, ESXi, SAP, the internet and work hosts: answering or not,
// how fast, the last 30 checks, and since when. A second page tests the internet speed
// (ping, download, upload) with Cloudflare's speed test servers.
#include <stdio.h>
#include <string.h>
#include "ui.h"

static lv_obj_t *s_root, *l_sum;
static int s_view;   // 0 hosts, 1 speed test

static void since_text(int64_t since, char *b, size_t n) {
    int64_t d = svc_now() - since;
    if (d < 3600) snprintf(b, n, T("%d min"), (int)(d / 60));
    else if (d < 86400) snprintf(b, n, T("%d h %d min"), (int)(d / 3600), (int)(d / 60 % 60));
    else snprintf(b, n, d / 86400 == 1 ? T("%d day") : T("%d days"), (int)(d / 86400));
}

static void rebuild(void);

static void tab_click(lv_event_t *e) {
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    if (v == s_view) return;
    s_view = v;
    rebuild();
}

static void tabs(void) {
    static const char *const NAMES[] = {N_("Hosts"), N_("Speed test")};
    int x = BODY_W - 24;
    for (int i = 1; i >= 0; i--) {   // right-aligned: place the last one first
        lv_obj_t *c = ui_pill(s_root, 0, 6, T(NAMES[i]), A_NET, s_view == i ? C_TEXT : C_MUTED);
        lv_obj_set_style_text_font(c, &font_m, 0);
        lv_obj_set_style_pad_hor(c, 16, 0);
        lv_obj_set_style_pad_ver(c, 6, 0);
        lv_obj_set_style_bg_color(c, s_view == i ? ui_mix(C_CARD, A_NET, 45) : ui_mix(C_CARD, A_NET, 12), 0);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(c, 8);
        lv_obj_add_event_cb(c, tab_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_update_layout(c);
        x -= lv_obj_get_width(c);
        lv_obj_set_x(c, x);
        x -= 10;
    }
}

// ---------- hosts ----------
static void hosts(void) {
    watch_t w[9];
    int n = svc_watch(w, 9);
    if (!n) {
        ui_text_at(s_root, 40, 40, &font_l, C_MUTED, T("Nothing to watch yet."));
        ui_text_at(s_root, 40, 80, &font_m, C_DIM, T("Add hosts on the phone page or in menuconfig."));
        return;
    }
    int up = 0;
    for (int i = 0; i < n; i++) up += w[i].up;
    char b[80];
    snprintf(b, sizeof b, T("%d of %d answering"), up, n);
    l_sum = ui_text_at(s_root, 28, 6, &font_l, up == n ? C_GOOD : C_WARN, b);
    ui_text_at(s_root, 300, 12, &font_s, C_DIM, T("checked every 30 s"));
    for (int i = 0; i < n && i < 6; i++) {
        watch_t *x = &w[i];
        int col = i % 3, row = i / 3;
        lv_obj_t *c = ui_card(s_root, 24 + col * 300, 48 + row * 240, 288, 228);
        uint32_t sc = x->up ? C_GOOD : C_BAD;
        if (!x->up) {
            lv_obj_set_style_border_color(c, lv_color_hex(C_BAD), 0);
            lv_obj_set_style_bg_color(c, ui_mix(C_CARD, C_BAD, 10), 0);
        }
        lv_obj_t *dot = ui_box(c, 20, 24, 12, 12);
        lv_obj_set_style_radius(dot, 6, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(sc), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        ui_text_at(c, 42, 14, &font_m, C_TEXT, x->name);
        snprintf(b, sizeof b, "%s:%d%s", x->host, x->port, x->path);
        lv_obj_t *h = ui_text_at(c, 20, 42, &font_s, C_DIM, b);
        lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(h, 250, 20);
        if (x->up) snprintf(b, sizeof b, "%d ms", x->ms);
        else if (x->code) snprintf(b, sizeof b, "HTTP %d", x->code);   // answers, but with an error (SAP down)
        else snprintf(b, sizeof b, "%s", T("no answer"));
        ui_text_at(c, 20, 66, &font_xl, x->up ? C_TEXT : C_BAD, b);
        // last 30 checks: bars, red where it failed
        int mx = 1;
        for (int k = 0; k < 30; k++)
            if (x->hist[k] > mx) mx = x->hist[k];
        int ok = 0, checked = 0;
        for (int k = 0; k < 30; k++) {
            int v = x->hist[k];  // -1 failed, -2 not checked yet
            ok += v >= 0;
            checked += v != -2;
            int hgt = v == -2 ? 3 : v < 0 ? 36 : 4 + v * 32 / mx;
            lv_obj_t *bar = ui_box(c, 20 + k * 8, 160 - hgt, 6, hgt);
            lv_obj_set_style_bg_color(bar, lv_color_hex(v == -2 ? C_LINE : v < 0 ? C_BAD : A_NET), 0);
            lv_obj_set_style_bg_opa(bar, v < 0 ? LV_OPA_80 : LV_OPA_COVER, 0);
            lv_obj_set_style_radius(bar, 2, 0);
        }
        char s[32];
        since_text(x->since, s, sizeof s);
        snprintf(b, sizeof b, x->up ? T("up %s  \xC2\xB7  %d%% ok") : T("down %s  \xC2\xB7  %d%% ok"), s, checked ? ok * 100 / checked : 0);
        ui_text_at(c, 20, 182, &font_s, x->up ? C_MUTED : C_BAD, b);
    }
}

// ---------- speed test ----------
#define C_PING A_CLOCK
#define C_DOWN A_NET
#define C_UP A_VOICE
static lv_obj_t *g_arc, *g_num, *g_unit, *g_phase, *g_status, *g_bar, *g_btn, *g_btn_l, *g_max;
static lv_obj_t *r_val[3], *r_sub[3], *h_card;
static int g_scale, g_state_shown = -1, g_hist_shown = -1;

static void start_click(lv_event_t *e) {
    (void)e;
    svc_speed_start();
}

static void fmt_mbps(char *b, size_t n, float v) {
    if (v <= 0) snprintf(b, n, "-");
    else if (v < 10) snprintf(b, n, "%.1f", (double)v);
    else snprintf(b, n, "%.0f", (double)v);
}

static void when_text(int64_t utc, char *b, size_t n) {
    dt_t t;
    dt_local(utc, svc_settings()->tz_min, &t);
    dt_t now = now_local();
    if (t.y == now.y && t.yday == now.yday) snprintf(b, n, "%s %02d:%02d", T("Today"), t.h, t.mi);
    else snprintf(b, n, "%s %d %s %02d:%02d", WDAY3[t.wday], t.d, MONTH3[t.m - 1], t.h, t.mi);
}

static void history(const speed_t *s) {
    lv_obj_clean(h_card);
    ui_text_at(h_card, 18, 12, &font_s, C_MUTED, T("Earlier tests"));
    ui_text_at(h_card, 170, 12, &font_s, C_DOWN, T("Down"));
    ui_text_at(h_card, 234, 12, &font_s, C_UP, T("Up"));
    ui_text_at(h_card, 306, 12, &font_s, C_PING, "Ping");
    if (!s->nhist) {
        ui_text_at(h_card, 18, 44, &font_s, C_DIM, T("None yet."));
        return;
    }
    char b[48];
    for (int i = 0; i < s->nhist && i < 5; i++) {
        const speed_result_t *r = &s->hist[i];
        int y = 40 + i * 25;
        when_text(r->when, b, sizeof b);
        ui_text_at(h_card, 18, y, &font_s, i ? C_MUTED : C_TEXT, b);
        fmt_mbps(b, sizeof b, r->down_mbps);
        ui_text_at(h_card, 170, y, &font_s, C_TEXT, b);
        fmt_mbps(b, sizeof b, r->up_mbps);
        ui_text_at(h_card, 234, y, &font_s, C_TEXT, b);
        snprintf(b, sizeof b, "%.0f", (double)r->ping_ms);
        ui_text_at(h_card, 306, y, &font_s, C_TEXT, b);
    }
}

static void speed_update(void) {
    speed_t s;
    svc_speed(&s);
    bool run = s.state == SPEED_PING || s.state == SPEED_DOWN || s.state == SPEED_UP;
    // the result shown: the running test, else the last one finished
    const speed_result_t *r = run || s.state == SPEED_DONE ? &s.cur : s.nhist ? &s.hist[0] : NULL;
    char b[64];

    // gauge: live speed while it runs, else the last download speed
    float v = run ? s.now_mbps : r ? r->down_mbps : 0;
    if (s.state == SPEED_PING || (!run && g_state_shown != s.state)) g_scale = 0;
    static const int SC[] = {10, 25, 50, 100, 250, 500, 1000, 2500};
    int need = 10;
    for (int i = 0; i < 8; i++)
        if (SC[i] >= v * 1.1f) { need = SC[i]; break; } else need = SC[i];
    if (need > g_scale) g_scale = need;
    lv_arc_set_value(g_arc, (int)(v * 1000 / g_scale));
    uint32_t col = s.state == SPEED_UP ? C_UP : s.state == SPEED_PING ? C_PING : C_DOWN;
    lv_obj_set_style_arc_color(g_arc, lv_color_hex(col), LV_PART_INDICATOR);
    snprintf(b, sizeof b, "%d", g_scale);
    ui_set_text(g_max, b);
    if (s.state == SPEED_PING) snprintf(b, sizeof b, "...");
    else fmt_mbps(b, sizeof b, v);
    ui_set_text(g_num, b);
    lv_obj_align(g_num, LV_ALIGN_TOP_MID, 0, 104);
    ui_set_text(g_unit, s.state == SPEED_PING ? "" : "Mbit/s");
    lv_obj_align(g_unit, LV_ALIGN_TOP_MID, 0, 196);
    const char *ph = s.state == SPEED_PING ? T("Ping") : s.state == SPEED_UP ? T("Upload")
                   : run || r ? T("Download") : "";
    ui_set_text(g_phase, ph);
    lv_obj_set_style_text_color(g_phase, lv_color_hex(col), 0);
    lv_obj_align(g_phase, LV_ALIGN_TOP_MID, 0, 222);

    // status line and progress
    if (s.state == SPEED_PING) snprintf(b, sizeof b, "%s", T("Measuring ping..."));
    else if (s.state == SPEED_DOWN) snprintf(b, sizeof b, "%s", T("Measuring download..."));
    else if (s.state == SPEED_UP) snprintf(b, sizeof b, "%s", T("Measuring upload..."));
    else if (s.state == SPEED_FAIL)
        snprintf(b, sizeof b, T("Test failed: %s"), s.err == SPEED_ERR_WIFI ? T("no Wi-Fi")
                 : s.err == SPEED_ERR_SERVER ? T("the test server does not answer") : T("the connection broke off"));
    else if (r) {
        char w[32];
        when_text(r->when, w, sizeof w);
        snprintf(b, sizeof b, s.server[0] ? T("%s  \xC2\xB7  Cloudflare %s") : "%s", w, s.server);
    } else snprintf(b, sizeof b, "%s", T("Not tested yet. A test takes about 20 s."));
    ui_set_text(g_status, b);
    lv_obj_set_style_text_color(g_status, lv_color_hex(s.state == SPEED_FAIL ? C_BAD : C_MUTED), 0);
    lv_obj_align(g_status, LV_ALIGN_TOP_MID, 0, 298);
    lv_obj_set_width(g_bar, run ? 472 * s.pct / 100 : 0);
    ui_set_text(g_btn_l, run ? T("Testing...") : r ? T("Test again") : T("Start test"));
    if (run) lv_obj_add_state(g_btn, LV_STATE_DISABLED);
    else lv_obj_remove_state(g_btn, LV_STATE_DISABLED);
    lv_obj_set_style_opa(g_btn, run ? LV_OPA_50 : LV_OPA_COVER, 0);

    // result cards
    if (r && r->ping_ms > 0) {
        snprintf(b, sizeof b, "%.0f ms", (double)r->ping_ms);
        ui_set_text(r_val[0], b);
        snprintf(b, sizeof b, T("jitter %.0f ms"), (double)r->jitter_ms);
        ui_set_text(r_sub[0], b);
    } else {
        ui_set_text(r_val[0], "-");
        ui_set_text(r_sub[0], "");
    }
    for (int k = 0; k < 2; k++) {
        float x = k ? (r ? r->up_mbps : 0) : (r ? r->down_mbps : 0);
        bool live = run && s.state == (k ? SPEED_UP : SPEED_DOWN);
        if (live) x = s.now_mbps;
        fmt_mbps(b, sizeof b, x);
        if (x > 0) snprintf(b + strlen(b), sizeof b - strlen(b), " Mbit/s");
        ui_set_text(r_val[1 + k], b);
        ui_set_text(r_sub[1 + k], live ? T("measuring...") : "");
    }
    if (g_hist_shown != s.nhist || (g_state_shown != s.state && s.state == SPEED_DONE)) {
        history(&s);
        g_hist_shown = s.nhist;
    }
    g_state_shown = s.state;
}

static void speed(void) {
    ui_text_at(s_root, 28, 6, &font_l, C_TEXT, T("Internet speed"));
    lv_obj_t *c = ui_card(s_root, 24, 48, 520, 468);
    g_arc = lv_arc_create(c);
    lv_obj_set_size(g_arc, 280, 280);
    lv_obj_align(g_arc, LV_ALIGN_TOP_MID, 0, 6);
    lv_arc_set_rotation(g_arc, 135);
    lv_arc_set_bg_angles(g_arc, 0, 270);
    lv_arc_set_range(g_arc, 0, 1000);
    lv_arc_set_value(g_arc, 0);
    lv_obj_remove_style(g_arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(g_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(g_arc, 18, 0);
    lv_obj_set_style_arc_width(g_arc, 18, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(g_arc, lv_color_hex(C_LINE), 0);
    lv_obj_t *z = ui_text_at(c, 0, 0, &font_s, C_DIM, "0");
    lv_obj_align(z, LV_ALIGN_TOP_MID, -78, 262);
    g_max = ui_text_at(c, 0, 0, &font_s, C_DIM, "");
    lv_obj_align(g_max, LV_ALIGN_TOP_MID, 78, 262);
    g_num = ui_label(c, &font_num, C_TEXT, "");
    g_unit = ui_label(c, &font_s, C_MUTED, "");
    g_phase = ui_label(c, &font_m, C_DOWN, "");
    g_status = ui_label(c, &font_m, C_MUTED, "");
    lv_obj_t *track = ui_box(c, 24, 334, 472, 6);
    lv_obj_set_style_bg_color(track, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 3, 0);
    g_bar = ui_box(c, 24, 334, 0, 6);
    lv_obj_set_style_bg_color(g_bar, lv_color_hex(A_NET), 0);
    lv_obj_set_style_bg_opa(g_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_bar, 3, 0);
    g_btn = ui_button(c, 130, 356, 260, 56, IC_GAUGE, "", A_NET, start_click, NULL);
    g_btn_l = lv_obj_get_child(g_btn, 1);
    lv_obj_t *note = ui_text_at(c, 24, 424, &font_s, C_DIM,
                                T("Measured by the display over its own Wi-Fi. A phone or a PC on a cable may get more."));
    lv_label_set_long_mode(note, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(note, 472);
    lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);

    static const char *const NAME[] = {N_("Ping"), N_("Download"), N_("Upload")};
    static const char *const ICON[] = {IC_ACTIVITY, IC_TRENDING_DOWN, IC_TRENDING_UP};
    static const uint32_t COL[] = {C_PING, C_DOWN, C_UP};
    for (int k = 0; k < 3; k++) {
        lv_obj_t *rc = ui_card(s_root, 556, 48 + k * 98, 356, 88);
        ui_icon_at(rc, 18, 14, &icon_22, COL[k], ICON[k]);
        ui_text_at(rc, 50, 14, &font_m, C_MUTED, T(NAME[k]));
        r_sub[k] = ui_text_at(rc, 18, 52, &font_s, C_DIM, "");
        r_val[k] = ui_label(rc, &font_xl, C_TEXT, "");
        lv_obj_align(r_val[k], LV_ALIGN_RIGHT_MID, -18, 0);
    }
    h_card = ui_card(s_root, 556, 342, 356, 174);
    g_scale = 0;
    g_state_shown = -1;
    g_hist_shown = -1;
    speed_update();
}

static void rebuild(void) {
    lv_obj_clean(s_root);
    if (s_view) speed();
    else hosts();
    tabs();
}

void netwatch_view(int view) {
    s_view = view;
    if (ui_current() == &APP_NET) rebuild();
}

static uint32_t s_last;
static void tick(void) {
    if (s_view) {   // the speed page moves 4 times a second
        speed_update();
        return;
    }
    if (lv_tick_elaps(s_last) < 5000) return;
    s_last = lv_tick_get();
    rebuild();
}

static void build(lv_obj_t *body) {
    s_root = ui_box(body, 0, 0, BODY_W, ui_body_h());
    s_last = lv_tick_get();
    rebuild();
}

const app_t APP_NET = {"netwatch", N_("Network watch"), IC_SERVER, N_("Router, NAS, servers, SAP and the internet: up, speed, history"),
                       A_NET, build, tick, false, false};
