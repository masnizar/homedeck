// Home control — Home Assistant lights, AC, fan, plugs, blinds, lock and scenes as big tiles.
#include <stdio.h>
#include <string.h>
#include "ui.h"

static lv_obj_t *s_root;
static hdev_t s_dev[24];
static int s_n;
static void rebuild(void);

static const char *dev_icon(int k) {
    switch (k) {
    case DEV_LIGHT: return IC_LIGHTBULB;
    case DEV_FAN: return IC_FAN;
    case DEV_AC: return IC_AIR_VENT;
    case DEV_PLUG: return IC_PLUG;
    case DEV_LOCK: return IC_LOCK;
    case DEV_BLIND: return IC_BLINDS;
    case DEV_SCENE: return IC_SPARKLES;
    default: return IC_GAUGE;
    }
}

static void tap(lv_event_t *e) {
    hdev_t *d = lv_event_get_user_data(e);
    svc_home_toggle(d->id);
    svc_beep(0);
    rebuild();
}

static void ac_step(lv_event_t *e) {
    intptr_t v = (intptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < s_n; i++)
        if (s_dev[i].kind == DEV_AC) svc_home_set(s_dev[i].id, s_dev[i].value + (int)v);
    rebuild();
}

static void state_text(const hdev_t *d, char *b, size_t n) {
    switch (d->kind) {
    case DEV_LIGHT: snprintf(b, n, d->on ? T("On \xC2\xB7 %d%%") : T("Off"), d->value); break;
    case DEV_FAN: snprintf(b, n, d->on ? T("Speed %d") : T("Off"), d->value); break;
    case DEV_AC: snprintf(b, n, d->on ? T("Cooling to %d\xC2\xB0") : T("Off"), d->value); break;
    case DEV_BLIND: snprintf(b, n, d->on ? T("Open %d%%") : T("Closed"), d->value); break;
    case DEV_LOCK: snprintf(b, n, d->on ? T("Locked") : T("Unlocked")); break;
    default: snprintf(b, n, "%s", d->on ? T("On") : T("Off"));
    }
}

static void rebuild(void) {
    lv_obj_clean(s_root);
    s_n = svc_home_list(s_dev, 24);
    char b[48];
    if (!s_n) {
        ui_text_at(s_root, 40, 40, &font_l, C_MUTED, T("Home Assistant is not set up."));
        ui_text_at(s_root, 40, 80, &font_m, C_DIM, T("Add its address, a token and your devices in menuconfig > HomeDeck."));
        return;
    }
    // sensors and scenes on the first line
    int x = 24;
    for (int i = 0; i < s_n; i++) {
        hdev_t *d = &s_dev[i];
        if (d->kind != DEV_SENSOR) continue;
        lv_obj_t *c = ui_card(s_root, x, 8, 200, 70);
        ui_icon_at(c, 16, 20, &icon_32, A_HOMECTL, strstr(d->id, "hum") ? IC_DROPLETS : IC_THERMOMETER);
        ui_text_at(c, 60, 10, &font_s, C_MUTED, d->name);
        if (strstr(d->id, "hum")) snprintf(b, sizeof b, "%d%%", d->value / 10);
        else snprintf(b, sizeof b, "%.1f\xC2\xB0" "C", d->value / 10.0);
        ui_text_at(c, 60, 30, &font_l, C_TEXT, b);
        x += 212;
    }
    for (int i = 0; i < s_n; i++) {
        hdev_t *d = &s_dev[i];
        if (d->kind != DEV_SCENE) continue;
        lv_obj_t *bt = ui_button(s_root, x, 8, 220, 70, IC_SPARKLES, d->name, A_HOMECTL, tap, d);
        (void)bt;
        x += 232;
    }
    // device tiles, 4 x 2
    int k = 0;
    for (int i = 0; i < s_n && k < 8; i++) {
        hdev_t *d = &s_dev[i];
        if (d->kind == DEV_SENSOR || d->kind == DEV_SCENE) continue;
        int col = k % 4, row = k / 4;
        lv_obj_t *t = ui_card(s_root, 24 + col * 226, 96 + row * 216, 214, 204);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(t, tap, LV_EVENT_CLICKED, d);
        bool on = d->on;
        if (on) {
            lv_obj_set_style_bg_color(t, ui_mix(C_CARD, A_HOMECTL, 22), 0);
            lv_obj_set_style_border_color(t, lv_color_hex(A_HOMECTL), 0);
        }
        lv_obj_t *ib = ui_box(t, 18, 18, 64, 64);
        lv_obj_set_style_radius(ib, 32, 0);
        lv_obj_set_style_bg_color(ib, on ? lv_color_hex(A_HOMECTL) : lv_color_hex(C_CARD2), 0);
        lv_obj_set_style_bg_opa(ib, LV_OPA_COVER, 0);
        lv_obj_t *ic = ui_label(ib, &icon_32, on ? 0x1B1240 : C_MUTED, dev_icon(d->kind));
        lv_obj_center(ic);
        ui_text_at(t, 18, 98, &font_l, C_TEXT, d->name);
        ui_text_at(t, 18, 130, &font_s, C_DIM, d->room);
        state_text(d, b, sizeof b);
        ui_text_at(t, 18, 156, &font_m, on ? A_HOMECTL : C_MUTED, b);
        if (d->kind == DEV_AC && d->on) {
            ui_button(t, 96, 18, 46, 46, IC_MINUS, NULL, A_HOMECTL, ac_step, (void *)(intptr_t)-1);
            ui_button(t, 150, 18, 46, 46, IC_PLUS, NULL, A_HOMECTL, ac_step, (void *)(intptr_t)1);
        }
        k++;
    }
}

static void build(lv_obj_t *body) {
    s_root = ui_box(body, 0, 0, BODY_W, ui_body_h());
    rebuild();
}

const app_t APP_HOMECTL = {"homectl", N_("Home control"), IC_LIGHTBULB,
                           N_("Lights, AC, fan, blinds, door lock and scenes via Home Assistant"),
                           A_HOMECTL, build, NULL, false, true};
