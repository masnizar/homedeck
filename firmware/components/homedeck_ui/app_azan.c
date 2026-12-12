// Azan — choose the azan recording (WAV on the SD card), volume, a softer Subuh, a reminder before,
// and which prayers play it. The bells in Prayer times are the same switches.
#include <stdio.h>
#include "ui.h"

static lv_obj_t *s_root, *a_bar, *a_bar_fill, *a_play_lbl, *a_next;
static char s_files[8][32];
static int s_nfiles, s_playing_file = -1;
static void rebuild(void);

static void pick(lv_event_t *e) {
    svc_settings()->azan_file = (int)(intptr_t)lv_event_get_user_data(e);
    svc_settings_save();
    rebuild();
}

static void preview(lv_event_t *e) {
    int f = (int)(intptr_t)lv_event_get_user_data(e);
    if (svc_azan_progress() >= 0 && s_playing_file == f) {
        svc_azan_play(-1, 0);
        s_playing_file = -1;
    } else {
        svc_azan_play(f, svc_settings()->azan_vol);
        s_playing_file = f;
    }
}

static void vol(lv_event_t *e) {
    int *v = lv_event_get_user_data(e);
    *v = lv_slider_get_value(lv_event_get_target(e));
    svc_settings_save();
}

static void pre(lv_event_t *e) {
    settings_t *s = svc_settings();
    s->azan_pre_min += (int)(intptr_t)lv_event_get_user_data(e) * 5;
    if (s->azan_pre_min < 0) s->azan_pre_min = 0;
    if (s->azan_pre_min > 30) s->azan_pre_min = 30;
    svc_settings_save();
    rebuild();
}

static void prayer_toggle(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    svc_settings()->adhan[i] = !svc_settings()->adhan[i];
    svc_settings_save();
    rebuild();
}

static lv_obj_t *slider(lv_obj_t *p, int x, int y, int *v, int lo) {
    lv_obj_t *sl = lv_slider_create(p);
    lv_obj_set_pos(sl, x, y);
    lv_obj_set_size(sl, 360, 14);
    lv_slider_set_range(sl, lo, 100);
    lv_slider_set_value(sl, *v, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(sl, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_color(sl, lv_color_hex(A_PRAY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sl, lv_color_white(), LV_PART_KNOB);
    lv_obj_add_event_cb(sl, vol, LV_EVENT_VALUE_CHANGED, v);
    return sl;
}

static void rebuild(void) {
    lv_obj_clean(s_root);
    settings_t *s = svc_settings();
    s_nfiles = svc_azan_files(s_files, 8);
    char b[80];
    lv_obj_t *c = ui_card(s_root, 24, 8, 440, 512);
    ui_text_at(c, 20, 16, &font_s, C_MUTED, T("AZAN RECORDING  \xC2\xB7  SD card /azan"));
    if (!s_nfiles) ui_text_at(c, 20, 60, &font_m, C_MUTED, T("No WAV files in /azan on the SD card.\nA soft chime plays instead."));
    for (int i = 0; i < s_nfiles && i < 6; i++) {
        bool sel = i == s->azan_file;
        lv_obj_t *r = ui_box(c, 12, 46 + i * 66, 416, 58);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(r, pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_set_style_radius(r, 12, 0);
        lv_obj_set_style_bg_color(r, sel ? ui_mix(C_CARD, A_PRAY, 24) : lv_color_hex(C_CARD), 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        lv_obj_t *dot = ui_box(r, 14, 19, 20, 20);
        lv_obj_set_style_radius(dot, 10, 0);
        lv_obj_set_style_border_width(dot, sel ? 6 : 2, 0);
        lv_obj_set_style_border_color(dot, lv_color_hex(sel ? A_PRAY : C_DIM), 0);
        ui_text_at(r, 48, 15, &font_m, C_TEXT, s_files[i]);
        ui_button(r, 340, 7, 64, 44, IC_PLAY, NULL, A_PRAY, preview, (void *)(intptr_t)i);
    }
    a_play_lbl = ui_text_at(c, 20, 452, &font_s, C_MUTED, "");
    a_bar = ui_box(c, 20, 478, 400, 8);
    lv_obj_set_style_bg_color(a_bar, lv_color_hex(C_LINE), 0);
    lv_obj_set_style_bg_opa(a_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(a_bar, 4, 0);
    a_bar_fill = ui_box(a_bar, 0, 0, 0, 8);
    lv_obj_set_style_bg_color(a_bar_fill, lv_color_hex(A_PRAY), 0);
    lv_obj_set_style_bg_opa(a_bar_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(a_bar_fill, 4, 0);

    lv_obj_t *d = ui_card(s_root, 480, 8, 432, 512);
    snprintf(b, sizeof b, "Volume  %d%%", s->azan_vol);
    ui_icon_at(d, 20, 18, &icon_22, A_PRAY, IC_VOLUME_2);
    ui_text_at(d, 52, 16, &font_m, C_TEXT, T("Volume"));
    slider(d, 40, 56, &s->azan_vol, 10);
    ui_icon_at(d, 20, 98, &icon_22, A_PRAY, IC_MOON_STAR);
    ui_text_at(d, 52, 96, &font_m, C_TEXT, T("Subuh volume (softer at night)"));
    slider(d, 40, 136, &s->azan_subuh_vol, 0);
    ui_icon_at(d, 20, 180, &icon_22, A_PRAY, IC_BELL);
    ui_text_at(d, 52, 170, &font_m, C_TEXT, T("Reminder before"));
    ui_text_at(d, 52, 194, &font_s, C_DIM, T("a short chime"));
    ui_button(d, 270, 172, 44, 44, IC_MINUS, NULL, A_PRAY, pre, (void *)(intptr_t)-1);
    snprintf(b, sizeof b, s->azan_pre_min ? "%d m" : T("off"), s->azan_pre_min);
    lv_obj_t *pl = ui_label(d, &font_m, C_TEXT, b);
    lv_obj_set_pos(pl, 322, 182);
    ui_button(d, 368, 172, 44, 44, IC_PLUS, NULL, A_PRAY, pre, (void *)(intptr_t)1);
    ui_text_at(d, 20, 244, &font_s, C_MUTED, T("PLAY AZAN FOR"));
    static const int P[5] = {PR_FAJR, PR_DHUHR, PR_ASR, PR_MAGHRIB, PR_ISHA};
    for (int i = 0; i < 5; i++) {
        int p = P[i];
        lv_obj_t *ch = ui_box(d, 20 + (i % 3) * 132, 272 + (i / 3) * 60, 122, 50);
        lv_obj_add_flag(ch, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(ch, prayer_toggle, LV_EVENT_CLICKED, (void *)(intptr_t)p);
        lv_obj_set_style_radius(ch, 25, 0);
        lv_obj_set_style_bg_opa(ch, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(ch, s->adhan[p] ? lv_color_hex(A_PRAY) : lv_color_hex(C_CARD2), 0);
        lv_obj_center(ui_label(ch, &font_m, s->adhan[p] ? 0x06281C : C_MUTED, PRAYER[p]));
    }
    a_next = ui_text_at(d, 20, 410, &font_m, C_TEXT, "");
    lv_obj_set_width(a_next, 392);
}

static void tick(void) {
    const settings_t *s = svc_settings();
    int pr = svc_azan_progress();
    char b[120];
    if (pr >= 0 && s_playing_file >= 0) snprintf(b, sizeof b, T("Playing %s  \xC2\xB7  tap play again to stop"), s_files[s_playing_file]);
    else { b[0] = 0; s_playing_file = -1; }
    ui_set_text(a_play_lbl, b);
    lv_obj_set_width(a_bar_fill, pr > 0 ? 400 * pr / 100 : 0);
    next_prayer_t np = next_prayer();
    char hm[16];
    fmt_hm(hm, np.at_min, s->h24);
    int v = np.idx == PR_FAJR ? s->azan_subuh_vol : s->azan_vol;
    if (s->adhan[np.idx])
        snprintf(b, sizeof b, np.tomorrow ? T("Next azan: %s tomorrow %s\n%s at %d%%") : T("Next azan: %s %s\n%s at %d%%"),
                 PRAYER[np.idx], hm, s_nfiles ? s_files[s->azan_file < s_nfiles ? s->azan_file : 0] : T("chime"), v);
    else snprintf(b, sizeof b, T("Next prayer %s %s: azan switched off"), PRAYER[np.idx], hm);
    ui_set_text(a_next, b);
}

static void build(lv_obj_t *body) {
    s_root = ui_box(body, 0, 0, BODY_W, ui_body_h());
    rebuild();
}

const app_t APP_AZAN = {"azan", N_("Azan player"), IC_SPEAKER, N_("Azan from the SD card at prayer times, softer Subuh, reminder"),
                        A_PRAY, build, tick, false, false};
