// Tennis today — ATP and WTA matches of the day (live, upcoming, finished) from ESPN's public scoreboard.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

#define MAXM 48
static tmatch_t *s_m;          // lv_malloc'd while the app is open
static int s_n, s_tour;        // s_tour: 0 all, 1 ATP, 2 WTA
static int64_t s_updated;
static lv_obj_t *s_list, *s_chip[3], *s_upd;
static uint32_t s_last;

static int rank(const tmatch_t *m) { return m->state == TM_LIVE ? 0 : m->state == TM_SCHEDULED ? 1 : 2; }

static int cmp(const void *a, const void *b) {
    const tmatch_t *x = a, *y = b;
    if (rank(x) != rank(y)) return rank(x) - rank(y);
    if (x->state == TM_FINAL) return x->start < y->start ? 1 : x->start > y->start ? -1 : 0;  // newest result first
    return x->start < y->start ? -1 : x->start > y->start ? 1 : 0;
}

static void row(lv_obj_t *p, const tmatch_t *m) {
    lv_obj_t *c = ui_card(p, 0, 0, 888, 104);
    char b[128];
    if (m->state == TM_LIVE) {
        ui_pill(c, 18, 38, "LIVE", C_BAD, C_BAD);
    } else if (m->state == TM_SCHEDULED) {
        dt_t t, now = now_local();
        dt_local(m->start, svc_settings()->tz_min, &t);
        fmt_hm(b, t.h * 60 + t.mi, svc_settings()->h24);
        ui_text_at(c, 18, 26, &font_l, C_TEXT, b);
        if (t.d != now.d) {
            snprintf(b, sizeof b, "%s %d", WDAY3[t.wday], t.d);
            ui_text_at(c, 18, 60, &font_s, C_MUTED, b);
        }
    } else {
        ui_text_at(c, 18, 38, &font_m, C_DIM, T("Final"));
    }
    snprintf(b, sizeof b, "%s  \xC2\xB7  %s  \xC2\xB7  %s%s%s", m->tour, m->event, m->round,
             m->court[0] ? "  \xC2\xB7  " : "", m->court);
    lv_obj_t *ev = ui_text_at(c, 132, 10, &font_s, C_MUTED, b);
    lv_label_set_long_mode(ev, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(ev, 730);
    for (int p2 = 0; p2 < 2; p2++) {
        int y = 36 + p2 * 32;
        bool won = m->winner == p2, lost = m->winner == !p2;
        if (m->seed[p2]) {
            snprintf(b, sizeof b, "%d", m->seed[p2]);
            ui_text_at(c, 132, y + 3, &font_s, C_DIM, b);
        }
        lv_obj_t *nm = ui_text_at(c, 160, y, &font_m, lost ? C_MUTED : C_TEXT, m->name[p2]);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(nm, 420);
        if (won) ui_icon_at(c, 590, y + 1, &icon_22, A_TENNIS, IC_CHECK);
        for (int s = 0; s < 5; s++) {
            if (m->sets[p2][s] < 0) continue;
            snprintf(b, sizeof b, "%d", m->sets[p2][s]);
            bool last = s == 4 || m->sets[p2][s + 1] < 0;
            bool set_won = m->sets[p2][s] > m->sets[!p2][s];
            uint32_t col = m->state == TM_LIVE && last ? A_TENNIS : set_won ? C_TEXT : C_DIM;
            ui_text_at(c, 650 + s * 46, y - 3, &font_l, col, b);
        }
    }
}

static void fill(void) {
    lv_obj_clean(s_list);
    int shown = 0;
    for (int i = 0; i < s_n; i++) {
        const tmatch_t *m = &s_m[i];
        if ((s_tour == 1 && strcmp(m->tour, "ATP")) || (s_tour == 2 && strcmp(m->tour, "WTA"))) continue;
        row(s_list, m);
        shown++;
    }
    if (!shown) {
        lv_obj_t *c = ui_card(s_list, 0, 0, 888, 150);
        ui_icon_at(c, 28, 50, &icon_48, A_TENNIS, IC_TENNIS_BALL);
        ui_text_at(c, 100, 40, &font_l, C_TEXT, s_updated ? T("No tour matches today") : T("Loading the scoreboard..."));
        ui_text_at(c, 100, 80, &font_m, C_MUTED,
                   s_updated ? T("Off-season or a rest day: nothing on the ATP and WTA scoreboards.")
                             : T("Needs Wi-Fi: results come from ESPN's public scoreboard."));
    }
    for (int i = 0; i < 3; i++) {
        lv_obj_set_style_bg_color(s_chip[i], ui_mix(C_CARD, A_TENNIS, s_tour == i ? 40 : 8), 0);
        lv_obj_set_style_text_color(s_chip[i], lv_color_hex(s_tour == i ? C_TEXT : C_MUTED), 0);
    }
}

static void chip_click(lv_event_t *e) {
    s_tour = (int)(intptr_t)lv_event_get_user_data(e);
    fill();
}

static void load(void) {
    s_n = svc_tennis_today(s_m, MAXM, &s_updated);
    qsort(s_m, s_n, sizeof *s_m, cmp);
}

static void free_list(lv_event_t *e) {
    (void)e;
    lv_free(s_m);
    s_m = NULL;
}

static void build(lv_obj_t *body) {
    s_m = lv_malloc(sizeof(tmatch_t) * MAXM);
    lv_obj_add_event_cb(body, free_list, LV_EVENT_DELETE, NULL);
    static const char *names[3] = {N_("All"), "ATP", "WTA"};
    for (int i = 0; i < 3; i++) {
        s_chip[i] = ui_pill(body, 24 + i * 96, 10, names[i], A_TENNIS, C_MUTED);
        lv_obj_set_style_text_font(s_chip[i], &font_m, 0);
        lv_obj_set_style_pad_hor(s_chip[i], 22, 0);
        lv_obj_set_style_pad_ver(s_chip[i], 8, 0);
        lv_obj_add_flag(s_chip[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(s_chip[i], chip_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    s_upd = ui_label(body, &font_s, C_DIM, "");
    s_list = ui_box(body, 24, 64, 888, ui_body_h() - 64);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 10, 0);
    lv_obj_set_style_pad_bottom(s_list, 12, 0);
    load();
    fill();
    s_last = 0;
}

static void tick(void) {
    if (s_last && lv_tick_get() - s_last < 5000) return;   // the data changes once a minute at most
    s_last = lv_tick_get();
    int64_t before = s_updated;
    load();
    if (s_updated != before) fill();
    char b[64] = "";
    if (s_updated) {
        dt_t t;
        dt_local(s_updated, svc_settings()->tz_min, &t);
        char hm[16];
        fmt_hm(hm, t.h * 60 + t.mi, svc_settings()->h24);
        snprintf(b, sizeof b, T("ESPN scoreboard  \xC2\xB7  updated %s"), hm);
    }
    ui_set_text(s_upd, b);
    lv_obj_align(s_upd, LV_ALIGN_TOP_RIGHT, -26, 20);
}

const app_t APP_TENNIS = {"tennis", N_("Tennis today"), IC_TENNIS_BALL,
                          N_("ATP and WTA matches of the day: live scores, schedule, results"),
                          A_TENNIS, build, tick, false, false};
