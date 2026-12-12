// Quran player — all 114 surahs, streamed recitation (or MP3 files on the SD card), sleep timer.
#include <stdio.h>
#include <string.h>
#include "ui.h"

static lv_obj_t *s_list, *s_num, *s_name, *s_mean, *s_info, *s_bar, *s_pos, *s_len, *s_play, *s_rec, *s_state;
static lv_obj_t *s_sleep[4], *s_vol_lbl;
static int s_shown = -1, s_hl;
static const int QUICK[] = {18, 36, 67, 55, 56};
static const int SLEEP_MIN[4] = {0, 15, 30, 60};

static void fmt_ms(char *b, int n, int s) {
    if (s >= 3600) snprintf(b, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(b, n, "%d:%02d", s / 60, s % 60);
}

static void play_click(lv_event_t *e) { svc_quran_play((int)(intptr_t)lv_event_get_user_data(e)); }

static void toggle_click(lv_event_t *e) {
    (void)e;
    quran_t q;
    svc_quran(&q);
    if (!q.surah) svc_quran_play(s_shown > 0 ? s_shown : 1);
    else svc_quran_pause(q.playing);
}

static void step_click(lv_event_t *e) {
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    quran_t q;
    svc_quran(&q);
    int n = (q.surah ? q.surah : 1) + d;
    if (n < 1) n = 114;
    if (n > 114) n = 1;
    svc_quran_play(n);
}

static void reciter_click(lv_event_t *e) {
    (void)e;
    settings_t *s = svc_settings();
    s->quran_reciter = (s->quran_reciter + 1) % RECITER_N;
    svc_settings_save();
    ui_set_text(s_rec, RECITER[s->quran_reciter]);
    quran_t q;
    svc_quran(&q);
    if (q.surah && q.playing) svc_quran_play(q.surah);   // hear the new voice at once
}

static void sleep_click(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    svc_quran_sleep(SLEEP_MIN[i]);
}

static void next_toggle(lv_event_t *e) {
    svc_settings()->quran_next = lv_obj_has_state(lv_event_get_current_target(e), LV_STATE_CHECKED);
    svc_settings_save();
}

static void vol_click(lv_event_t *e) {
    settings_t *s = svc_settings();
    s->quran_vol += (int)(intptr_t)lv_event_get_user_data(e);
    if (s->quran_vol < 10) s->quran_vol = 10;
    if (s->quran_vol > 100) s->quran_vol = 100;
    svc_settings_save();
    char b[16];
    snprintf(b, sizeof b, "%d%%", s->quran_vol);
    ui_set_text(s_vol_lbl, b);
}

static void list_build(lv_obj_t *card) {
    ui_text_at(card, 20, 14, &font_s, C_MUTED, T("QUICK"));
    for (int i = 0; i < 5; i++) {
        char b[24];
        snprintf(b, sizeof b, "%s", SURAH[QUICK[i] - 1].name);
        lv_obj_t *p = ui_pill(card, 0, 0, b, A_QURAN, C_TEXT);
        lv_obj_set_pos(p, 20 + (i % 3) * 132, 40 + (i / 3) * 40);
        lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(p, 4);
        lv_obj_add_event_cb(p, play_click, LV_EVENT_CLICKED, (void *)(intptr_t)QUICK[i]);
    }
    dt_t n = now_local();
    if (n.wday == 4)  // Friday (Mon = 0): the sunnah of reading Al-Kahf
        ui_pill(card, 284, 80, T("Friday: Al-Kahf"), C_GOOD, C_GOOD);
    s_list = ui_box(card, 8, 128, 404, 384);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 4, 0);
    for (int i = 0; i < 114; i++) {
        lv_obj_t *r = ui_box(s_list, 0, 0, 404, 60);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(r, 12, 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(r, lv_color_hex(C_CARD), 0);
        lv_obj_set_style_bg_color(r, ui_mix(C_CARD, A_QURAN, 20), LV_STATE_PRESSED);
        lv_obj_add_event_cb(r, play_click, LV_EVENT_CLICKED, (void *)(intptr_t)(i + 1));
        lv_obj_t *badge = ui_box(r, 10, 10, 40, 40);
        lv_obj_set_style_radius(badge, 20, 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(badge, ui_mix(C_CARD, A_QURAN, 18), 0);
        char b[48];
        snprintf(b, sizeof b, "%d", i + 1);
        lv_obj_center(ui_label(badge, &font_s, A_QURAN, b));
        ui_text_at(r, 64, 6, &font_m, C_TEXT, SURAH[i].name);
        snprintf(b, sizeof b, "%s  \xC2\xB7  %d ayat", T(SURAH[i].meaning), SURAH[i].ayahs);
        lv_obj_t *m = ui_text_at(r, 64, 32, &font_s, C_MUTED, b);
        lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(m, 330);
    }
}

static void build(lv_obj_t *body) {
    s_shown = -1;
    s_hl = 0;
    list_build(ui_card(body, 24, 8, 420, ui_body_h() - 16));

    lv_obj_t *c = ui_card(body, 456, 8, 456, 312);
    lv_obj_set_style_bg_color(c, ui_mix(C_CARD, A_QURAN, 7), 0);
    ui_icon_at(c, 24, 22, &icon_32, A_QURAN, IC_BOOK_OPEN);
    s_num = ui_text_at(c, 70, 26, &font_s, C_MUTED, "");
    s_state = ui_text_at(c, 0, 26, &font_s, A_QURAN, "");
    s_name = ui_text_at(c, 24, 66, &font_xl, C_TEXT, "");
    s_mean = ui_text_at(c, 24, 110, &font_m, C_MUTED, "");
    s_info = ui_text_at(c, 24, 138, &font_s, C_DIM, "");
    s_bar = lv_bar_create(c);
    lv_obj_set_pos(s_bar, 24, 182);
    lv_obj_set_size(s_bar, 408, 8);
    lv_obj_set_style_bg_color(s_bar, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_bar, lv_color_hex(A_QURAN), LV_PART_INDICATOR);
    lv_bar_set_range(s_bar, 0, 1000);
    s_pos = ui_text_at(c, 24, 196, &font_s, C_MUTED, "");
    s_len = ui_label(c, &font_s, C_MUTED, "");
    ui_button(c, 104, 236, 64, 56, IC_SKIP_BACK, NULL, A_QURAN, step_click, (void *)(intptr_t)-1);
    s_play = ui_button(c, 188, 228, 80, 72, IC_PLAY, NULL, A_QURAN, toggle_click, NULL);
    ui_button(c, 288, 236, 64, 56, IC_SKIP_FORWARD, NULL, A_QURAN, step_click, (void *)(intptr_t)1);

    lv_obj_t *o = ui_card(body, 456, 332, 456, ui_body_h() - 340);
    ui_icon_at(o, 20, 18, &icon_22, C_MUTED, IC_MIC);
    ui_text_at(o, 52, 16, &font_m, C_MUTED, T("Reciter"));
    lv_obj_t *rb = ui_button(o, 180, 8, 256, 42, NULL, NULL, A_QURAN, reciter_click, NULL);
    s_rec = ui_label(rb, &font_m, C_TEXT, RECITER[svc_settings()->quran_reciter % RECITER_N]);
    ui_icon_at(o, 20, 66, &icon_22, C_MUTED, IC_REPEAT);
    ui_text_at(o, 52, 64, &font_m, C_MUTED, T("Play the next surah"));
    ui_toggle(o, 376, 58, svc_settings()->quran_next, A_QURAN, next_toggle, NULL);
    ui_icon_at(o, 20, 112, &icon_22, C_MUTED, IC_MOON);
    ui_text_at(o, 52, 110, &font_m, C_MUTED, T("Sleep"));
    static const char *sl[4] = {N_("Off"), "15 m", "30 m", "60 m"};
    for (int i = 0; i < 4; i++) {
        s_sleep[i] = ui_pill(o, 140 + i * 74, 110, sl[i], A_QURAN, C_MUTED);
        lv_obj_add_flag(s_sleep[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(s_sleep[i], 8);
        lv_obj_add_event_cb(s_sleep[i], sleep_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    ui_icon_at(o, 20, 156, &icon_22, C_MUTED, IC_VOLUME_2);
    ui_button(o, 140, 148, 52, 36, IC_MINUS, NULL, A_QURAN, vol_click, (void *)(intptr_t)-10);
    s_vol_lbl = ui_text_at(o, 210, 154, &font_m, C_TEXT, "");
    ui_button(o, 270, 148, 52, 36, IC_PLUS, NULL, A_QURAN, vol_click, (void *)(intptr_t)10);
    char b[16];
    snprintf(b, sizeof b, "%d%%", svc_settings()->quran_vol);
    ui_set_text(s_vol_lbl, b);
}

static void tick(void) {
    quran_t q;
    svc_quran(&q);
    int show = q.surah ? q.surah : 18;   // nothing chosen yet: suggest Al-Kahf
    char b[96];
    if (show != s_shown) {
        s_shown = show;
        const surah_t *s = &SURAH[show - 1];
        snprintf(b, sizeof b, "SURAH %d", show);
        ui_set_text(s_num, b);
        ui_set_text(s_name, s->name);
        ui_set_text(s_mean, s->meaning);
        snprintf(b, sizeof b, "%d ayat  \xC2\xB7  %s", s->ayahs, s->meccan ? "Makkiyah" : "Madaniyah");
        ui_set_text(s_info, b);
        if (s_list) lv_obj_scroll_to_view(lv_obj_get_child(s_list, show - 1), LV_ANIM_ON);
    }
    if (s_list && q.surah != s_hl) {   // highlight the playing surah in the list
        if (s_hl > 0) lv_obj_set_style_bg_color(lv_obj_get_child(s_list, s_hl - 1), lv_color_hex(C_CARD), 0);
        if (q.surah > 0) lv_obj_set_style_bg_color(lv_obj_get_child(s_list, q.surah - 1), ui_mix(C_CARD, A_QURAN, 22), 0);
        s_hl = q.surah;
    }
    const char *st = q.err[0] ? q.err : q.loading ? T("Loading...") : q.playing ? (q.offline ? T("Playing from SD card") : T("Playing"))
                                                   : q.surah ? T("Paused") : T("Tap a surah");
    ui_set_text(s_state, st);
    lv_obj_set_style_text_color(s_state, lv_color_hex(q.err[0] ? C_BAD : A_QURAN), 0);
    lv_obj_align(s_state, LV_ALIGN_TOP_RIGHT, -24, 26);
    lv_bar_set_value(s_bar, q.len_s ? q.pos_s * 1000 / q.len_s : 0, LV_ANIM_OFF);
    fmt_ms(b, sizeof b, q.pos_s);
    ui_set_text(s_pos, q.surah ? b : "");
    if (q.len_s) fmt_ms(b, sizeof b, q.len_s);
    else strcpy(b, q.surah ? "--:--" : "");
    ui_set_text(s_len, b);
    lv_obj_align(s_len, LV_ALIGN_TOP_RIGHT, -24, 196);
    ui_set_text(lv_obj_get_child(s_play, 0), q.playing || q.loading ? IC_PAUSE : IC_PLAY);
    int cur = 0;
    for (int i = 1; i < 4; i++)
        if (q.sleep_left_s > 0 && q.sleep_left_s <= SLEEP_MIN[i] * 60 && (cur == 0)) cur = i;
    for (int i = 0; i < 4; i++) {
        bool on = i == cur;
        if (i && on) {
            snprintf(b, sizeof b, "%d:%02d", q.sleep_left_s / 60, q.sleep_left_s % 60);
            ui_set_text(s_sleep[i], b);
        } else if (i) {
            static const char *sl[4] = {N_("Off"), "15 m", "30 m", "60 m"};
            ui_set_text(s_sleep[i], sl[i]);
        }
        lv_obj_set_style_bg_color(s_sleep[i], ui_mix(C_CARD, A_QURAN, on ? 45 : 10), 0);
        lv_obj_set_style_text_color(s_sleep[i], lv_color_hex(on ? C_TEXT : C_MUTED), 0);
    }
}

const app_t APP_QURAN = {"quran", N_("Quran"), IC_BOOK_OPEN, N_("114 surahs, 6 reciters, streamed or from the SD card; sleep timer"),
                         A_QURAN, build, tick, false, false};
