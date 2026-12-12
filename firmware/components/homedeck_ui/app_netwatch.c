// Network watch — routers, NAS, ESXi, SAP, the internet and work hosts: answering or not,
// how fast, the last 30 checks, and since when.
#include <stdio.h>
#include "ui.h"

static lv_obj_t *s_root, *l_sum;

static void since_text(int64_t since, char *b, size_t n) {
    int64_t d = svc_now() - since;
    if (d < 3600) snprintf(b, n, T("%d min"), (int)(d / 60));
    else if (d < 86400) snprintf(b, n, T("%d h %d min"), (int)(d / 3600), (int)(d / 60 % 60));
    else snprintf(b, n, d / 86400 == 1 ? T("%d day") : T("%d days"), (int)(d / 86400));
}

static void rebuild(void) {
    lv_obj_clean(s_root);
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

static uint32_t s_last;
static void tick(void) {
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
