// Photo frame — family photos full screen with a slow cross-fade, the time in a corner.
// Photos: SD card (/sdcard/photos) and pictures picked in Google Photos (Picker API, linked with a QR code).
// Tap: controls. Can be the idle screen instead of Today (Settings in the Sources panel).
#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "src/misc/cache/instance/lv_image_cache.h"   // lv_image_cache_drop: the frame reuses pixel buffers

#define SLIDE_MS 15000
static lv_obj_t *s_img[2], *s_time, *s_date, *s_cap, *s_ctl, *s_count, *s_pause, *s_src, *s_empty;
static lv_image_dsc_t s_dsc[2];
static int s_front, s_idx, s_want;
static bool s_paused;
static uint32_t s_shown_at, s_ctl_at, s_asked_at;

static void show_controls(bool on) {
    if (on) { lv_obj_remove_flag(s_ctl, LV_OBJ_FLAG_HIDDEN); s_ctl_at = lv_tick_get(); }
    else lv_obj_add_flag(s_ctl, LV_OBJ_FLAG_HIDDEN);
}

static void fade_cb(void *o, int32_t v) { lv_obj_set_style_opa(o, (lv_opa_t)v, 0); }

// put photo i on the back image and fade it in; false while the service is still loading it
static bool present(int i, bool fade) {
    const uint16_t *px;
    int w, h;
    char cap[64] = "";
    if (!svc_photo(i, &px, &w, &h, cap, sizeof cap)) return false;
    int back = !s_front;
    lv_image_dsc_t *d = &s_dsc[back];
    lv_image_cache_drop(d);
    memset(d, 0, sizeof *d);
    d->header.magic = LV_IMAGE_HEADER_MAGIC;
    d->header.cf = LV_COLOR_FORMAT_RGB565;
    d->header.w = w;
    d->header.h = h;
    d->header.stride = w * 2;
    d->data_size = w * h * 2;
    d->data = (const uint8_t *)px;
    lv_image_set_src(s_img[back], d);
    lv_obj_move_to_index(s_img[back], 2);   // children: empty, old photo, new photo, overlays
    if (fade) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_img[back]);
        lv_anim_set_exec_cb(&a, fade_cb);
        lv_anim_set_values(&a, 0, 255);
        lv_anim_set_duration(&a, 900);
        lv_anim_start(&a);
    } else {
        lv_obj_set_style_opa(s_img[back], 255, 0);
    }
    s_front = back;
    s_idx = i;
    s_shown_at = lv_tick_get();
    ui_set_text(s_cap, cap);
    return true;
}

static void step(int d) {
    photo_info_t pi;
    svc_photo_info(&pi);
    if (!pi.count) return;
    s_want = ((s_idx + d) % pi.count + pi.count) % pi.count;
}

static void close_click(lv_event_t *e) { (void)e; ui_open(&APP_HOME); }
static void prev_click(lv_event_t *e) { (void)e; step(-1); s_ctl_at = lv_tick_get(); }
static void next_click(lv_event_t *e) { (void)e; step(1); s_ctl_at = lv_tick_get(); }
static void pause_click(lv_event_t *e) {
    (void)e;
    s_paused = !s_paused;
    ui_set_text(lv_obj_get_child(s_pause, 0), s_paused ? IC_PLAY : IC_PAUSE);
    s_ctl_at = lv_tick_get();
}
static void screen_click(lv_event_t *e) {
    (void)e;
    if (lv_obj_has_flag(s_src, LV_OBJ_FLAG_HIDDEN)) show_controls(lv_obj_has_flag(s_ctl, LV_OBJ_FLAG_HIDDEN));
}

// ---------- sources panel ----------
static lv_obj_t *s_qr, *s_gtxt, *s_gsub, *s_sdtxt;

static void idle_toggle(lv_event_t *e) {
    svc_settings()->idle_photos = lv_obj_has_state(lv_event_get_current_target(e), LV_STATE_CHECKED);
    svc_settings_save();
}
static void google_click(lv_event_t *e) { (void)e; svc_photo_google_start(); }
static void src_close(lv_event_t *e) { (void)e; lv_obj_add_flag(s_src, LV_OBJ_FLAG_HIDDEN); }
static void src_open(lv_event_t *e) {
    (void)e;
    show_controls(false);
    lv_obj_remove_flag(s_src, LV_OBJ_FLAG_HIDDEN);
}

void photo_show_sources(void) {
    if (ui_current() == &APP_PHOTO) src_open(NULL);
}

static void build_sources(lv_obj_t *root) {
    s_src = ui_box(root, 0, 0, SCR_W, SCR_H);
    lv_obj_add_flag(s_src, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_src, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_src, LV_OPA_70, 0);
    lv_obj_t *c = ui_card(s_src, 112, 40, 800, 520);
    ui_icon_at(c, 28, 26, &icon_32, A_PHOTO, IC_IMAGES);
    ui_text_at(c, 76, 28, &font_l, C_TEXT, T("Photo sources"));
    ui_button(c, 724, 18, 52, 52, IC_X, NULL, C_MUTED, src_close, NULL);
    // SD card
    lv_obj_t *sd = ui_box(c, 28, 92, 744, 84);
    lv_obj_set_style_bg_color(sd, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_opa(sd, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(sd, 14, 0);
    ui_icon_at(sd, 20, 26, &icon_32, C_MUTED, IC_HARD_DRIVE);
    ui_text_at(sd, 70, 14, &font_m, C_TEXT, T("SD card"));
    s_sdtxt = ui_text_at(sd, 70, 44, &font_s, C_MUTED, "");
    // Google Photos
    lv_obj_t *g = ui_box(c, 28, 190, 744, 232);
    lv_obj_set_style_bg_color(g, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_opa(g, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g, 14, 0);
    ui_icon_at(g, 20, 20, &icon_32, A_PHOTO, IC_CLOUD_DOWNLOAD);
    ui_text_at(g, 70, 14, &font_m, C_TEXT, "Google Photos");
    s_gtxt = ui_text_at(g, 70, 44, &font_m, C_TEXT, "");
    s_gsub = ui_text_at(g, 70, 76, &font_s, C_MUTED, "");
    lv_label_set_long_mode(s_gsub, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(s_gsub, 440);
    ui_button(g, 70, 168, 240, 48, IC_QR_CODE, T("Link / pick again"), A_PHOTO, google_click, NULL);
    lv_obj_t *qbg = ui_box(g, 548, 16, 180, 200);
    lv_obj_set_style_bg_color(qbg, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(qbg, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(qbg, 12, 0);
    s_qr = lv_qrcode_create(qbg);
    lv_qrcode_set_size(s_qr, 160);
    lv_qrcode_set_dark_color(s_qr, lv_color_hex(0x0B0E13));
    lv_qrcode_set_light_color(s_qr, lv_color_white());
    lv_obj_align(s_qr, LV_ALIGN_TOP_MID, 0, 10);
    ui_label(qbg, &font_s, 0x0B0E13, "");   // the sign-in code under the QR (child 1, set in sources_tick)
    // idle screen
    ui_icon_at(c, 32, 452, &icon_22, C_MUTED, IC_MOON_STAR);
    ui_text_at(c, 66, 448, &font_m, C_TEXT, T("Show photos when nobody touches the screen"));
    ui_toggle(c, 712, 444, svc_settings()->idle_photos, A_PHOTO, idle_toggle, NULL);
    lv_obj_add_flag(s_src, LV_OBJ_FLAG_HIDDEN);
}

static void sources_tick(void) {
    photo_info_t pi;
    svc_photo_info(&pi);
    char b[160];
    snprintf(b, sizeof b, T("%d photos in /sdcard/photos (JPEG, any size)"), pi.sd_count);
    ui_set_text(s_sdtxt, b);
    static const char *st[5] = {N_("Not linked"), N_("Step 1 of 2: sign in"), N_("Step 2 of 2: pick photos"), N_("Linked"), N_("Downloading...")};
    int gs = pi.google_state < 0 || pi.google_state > 4 ? 0 : pi.google_state;
    if (gs == 3 || gs == 4) snprintf(b, sizeof b, T("%s  \xC2\xB7  %d photos"), T(st[gs]), pi.google_count);
    else snprintf(b, sizeof b, "%s", T(st[gs]));
    ui_set_text(s_gtxt, b);
    const char *sub =
        gs == 0 ? T("Tap \"Link\". The phone signs in to Google; the display never sees the password.") :
        gs == 1 ? T("Scan the code with the phone, or open the address, and enter the code shown under it.") :
        gs == 2 ? T("Scan the code: Google Photos opens on the phone. Choose the family photos (up to 2000), tap Done.") :
                  T("Copies of the picked photos are kept on the SD card. Pick again to change them.");
    ui_set_text(s_gsub, sub);
    static char last[160];
    const char *url = gs == 1 || gs == 2 ? pi.google_url : "https://photos.google.com";
    if (strcmp(last, url)) {
        snprintf(last, sizeof last, "%s", url);
        lv_qrcode_update(s_qr, url, strlen(url));
    }
    lv_obj_t *code = lv_obj_get_child(lv_obj_get_parent(s_qr), 1);
    ui_set_text(code, gs == 1 ? pi.google_code : gs == 2 ? T("scan to pick") : "");
    lv_obj_align(code, LV_ALIGN_BOTTOM_MID, 0, -6);
}

// ---------- build / tick ----------
static void build(lv_obj_t *body) {
    lv_obj_set_style_bg_color(body, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_add_flag(body, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(body, screen_click, LV_EVENT_CLICKED, NULL);
    s_empty = ui_box(body, 0, 0, SCR_W, SCR_H);   // index 0: under the photos
    ui_icon_at(s_empty, 480, 200, &icon_64, A_PHOTO, IC_IMAGES);
    lv_obj_t *t = ui_label(s_empty, &font_l, C_TEXT, T("No photos yet"));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 290);
    t = ui_label(s_empty, &font_m, C_MUTED, T("Put JPEGs in /sdcard/photos, or tap and link Google Photos."));
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 330);
    for (int i = 0; i < 2; i++) {
        s_img[i] = lv_image_create(body);
        lv_obj_set_pos(s_img[i], 0, 0);
        lv_obj_set_size(s_img[i], SCR_W, SCR_H);
        lv_image_set_inner_align(s_img[i], LV_IMAGE_ALIGN_COVER);
        lv_obj_set_style_opa(s_img[i], 0, 0);
        lv_obj_remove_flag(s_img[i], LV_OBJ_FLAG_CLICKABLE);
    }
    // time and date, bottom left, on a soft shade
    lv_obj_t *shade = ui_box(body, 0, SCR_H - 170, SCR_W, 170);
    lv_obj_set_style_bg_color(shade, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_color(shade, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_grad_dir(shade, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(shade, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_grad_opa(shade, LV_OPA_60, 0);
    lv_obj_set_style_bg_opa(shade, LV_OPA_COVER, 0);
    lv_obj_remove_flag(shade, LV_OBJ_FLAG_CLICKABLE);
    s_time = ui_text_at(body, 40, SCR_H - 126, &font_xxl, C_TEXT, "");
    s_date = ui_text_at(body, 44, SCR_H - 58, &font_m, 0xD0D6E0, "");
    s_cap = ui_label(body, &font_m, 0xD0D6E0, "");
    // controls
    s_ctl = ui_box(body, 0, 0, SCR_W, SCR_H);
    lv_obj_remove_flag(s_ctl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *top = ui_box(s_ctl, 0, 0, SCR_W, 84);
    lv_obj_set_style_bg_color(top, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(top, LV_OPA_50, 0);
    ui_button(top, 20, 14, 56, 56, IC_X, NULL, C_TEXT, close_click, NULL);
    ui_icon_at(top, 96, 26, &icon_32, A_PHOTO, IC_IMAGES);
    ui_text_at(top, 140, 26, &font_l, C_TEXT, T("Photo frame"));
    s_count = ui_text_at(top, 330, 31, &font_m, C_MUTED, "");
    ui_button(top, 820, 14, 184, 56, IC_SETTINGS, T("Sources"), A_PHOTO, src_open, NULL);
    ui_button(s_ctl, 336, 258, 84, 84, IC_CHEVRON_LEFT, NULL, C_TEXT, prev_click, NULL);
    s_pause = ui_button(s_ctl, 470, 258, 84, 84, IC_PAUSE, NULL, C_TEXT, pause_click, NULL);
    ui_button(s_ctl, 604, 258, 84, 84, IC_CHEVRON_RIGHT, NULL, C_TEXT, next_click, NULL);
    build_sources(body);
    s_front = 0;
    s_idx = -1;
    s_want = 0;
    s_paused = false;
    s_asked_at = 0;
    s_shown_at = lv_tick_get();
    show_controls(false);
}

static void tick(void) {
    photo_info_t pi;
    svc_photo_info(&pi);
    const settings_t *st = svc_settings();
    dt_t n = now_local();
    char b[64];
    fmt_hm(b, n.h * 60 + n.mi, st->h24);
    ui_set_text(s_time, b);
    snprintf(b, sizeof b, "%s, %d %s", WDAY[n.wday], n.d, MONTH[n.m - 1]);
    ui_set_text(s_date, b);
    lv_obj_align(s_cap, LV_ALIGN_BOTTOM_RIGHT, -40, -24);
    if (pi.count) lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    if (pi.count) {
        if (!s_paused && s_idx >= 0 && s_want == s_idx && lv_tick_get() - s_shown_at > SLIDE_MS) step(1);
        if (s_want >= pi.count) s_want = 0;
        if (s_want != s_idx) {
            if (!s_asked_at) s_asked_at = lv_tick_get();
            if (present(s_want, s_idx >= 0)) s_asked_at = 0;
            else if (lv_tick_get() - s_asked_at > 8000) {   // a file that does not decode: skip it
                s_want = (s_want + 1) % pi.count;
                s_asked_at = 0;
            }
        }
        snprintf(b, sizeof b, "%d / %d", s_idx + 1, pi.count);
        ui_set_text(s_count, b);
    }
    if (!lv_obj_has_flag(s_ctl, LV_OBJ_FLAG_HIDDEN) && lv_tick_get() - s_ctl_at > 6000) show_controls(false);
    if (!lv_obj_has_flag(s_src, LV_OBJ_FLAG_HIDDEN)) sources_tick();
}

const app_t APP_PHOTO = {"photos", N_("Photo frame"), IC_IMAGES, N_("Family photos from the SD card or Google Photos, full screen"),
                         A_PHOTO, build, tick, true, false};
