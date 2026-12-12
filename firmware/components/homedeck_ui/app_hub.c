// Hub — Zigbee and Thread (Matter) devices on the S31's own 802.15.4 radio: no separate hub needed.
#include <stdio.h>
#include "ui.h"

static lv_obj_t *s_root, *l_join, *b_join;
static mesh_dev_t s_dev[16];
static int s_n;
static void rebuild(void);

static const char *mesh_icon(int k) {
    switch (k) {
    case MESH_TEMP: return IC_THERMOMETER;
    case MESH_DOOR: return IC_DOOR_CLOSED;
    case MESH_MOTION: return IC_PERSON_STANDING;
    case MESH_BUTTON: return IC_CIRCLE_DOT;
    case MESH_BULB: return IC_LIGHTBULB;
    case MESH_PLUG: return IC_PLUG;
    default: return IC_DROPLETS;
    }
}

static void value_text(const mesh_dev_t *d, char *b, size_t n) {
    if (!d->online) { snprintf(b, n, "%s", T("offline")); return; }
    switch (d->kind) {
    case MESH_TEMP: snprintf(b, n, "%.1f\xC2\xB0" "C", d->value / 10.0); break;
    case MESH_DOOR: snprintf(b, n, "%s", d->value ? T("Open") : T("Closed")); break;
    case MESH_MOTION: snprintf(b, n, "%s", d->value ? T("Motion") : T("Clear")); break;
    case MESH_BULB: snprintf(b, n, d->value ? T("On %d%%") : T("Off"), d->value); break;
    case MESH_PLUG: snprintf(b, n, d->value ? "%d W" : T("Off"), d->value); break;
    case MESH_LEAK: snprintf(b, n, "%s", d->value ? T("WATER!") : T("Dry")); break;
    default: snprintf(b, n, "%s", T("Ready"));
    }
}

static void join(lv_event_t *e) { (void)e; svc_mesh_permit_join(120); }
static void tap(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (s_dev[i].kind == MESH_BULB || s_dev[i].kind == MESH_PLUG) {
        svc_mesh_toggle(i);
        rebuild();
    }
}

static void rebuild(void) {
    lv_obj_clean(s_root);
    mesh_info_t mi;
    svc_mesh_info(&mi);
    s_n = svc_mesh_list(s_dev, 16);
    char b[64];
    // network card
    lv_obj_t *c = ui_card(s_root, 24, 8, 280, 512);
    ui_text_at(c, 20, 16, &font_s, C_MUTED, T("NETWORKS"));
    struct { const char *ic, *name; bool up; } nets[2] = {{IC_RADIO, "Zigbee", mi.zigbee_up}, {IC_WAYPOINTS, "Thread", mi.thread_up}};
    for (int i = 0; i < 2; i++) {
        int y = 44 + i * 70;
        ui_icon_at(c, 20, y + 6, &icon_32, A_HUB, nets[i].ic);
        ui_text_at(c, 64, y, &font_l, C_TEXT, nets[i].name);
        ui_pill(c, 64, y + 32, nets[i].up ? T("running") : T("off"), nets[i].up ? C_GOOD : C_BAD, nets[i].up ? C_GOOD : C_BAD);
    }
    snprintf(b, sizeof b, T("Channel %d  \xC2\xB7  PAN 0x%04X"), mi.channel, mi.pan_id);
    ui_text_at(c, 20, 196, &font_s, C_MUTED, b);
    snprintf(b, sizeof b, "Thread: %s (%s)", mi.thread_name, mi.role);
    ui_text_at(c, 20, 220, &font_s, C_MUTED, b);
    int on = 0;
    for (int i = 0; i < s_n; i++) on += s_dev[i].online;
    snprintf(b, sizeof b, "%d", on);
    ui_text_at(c, 20, 262, &font_xxl, C_TEXT, b);
    snprintf(b, sizeof b, T("of %d devices online"), s_n);
    ui_text_at(c, 20, 330, &font_m, C_MUTED, b);
    b_join = ui_button(c, 20, 380, 240, 64, IC_LINK, T("Pair a device"), A_HUB, join, NULL);
    l_join = ui_text_at(c, 20, 456, &font_s, C_DIM, T("Opens pairing for 2 minutes"));
    // device list, 2 columns
    for (int i = 0; i < s_n && i < 10; i++) {
        mesh_dev_t *d = &s_dev[i];
        int col = i % 2, row = i / 2;
        lv_obj_t *t = ui_card(s_root, 320 + col * 300, 8 + row * 104, 288, 96);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(t, tap, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        bool alert = d->online && ((d->kind == MESH_LEAK && d->value) || (d->kind == MESH_DOOR && d->value));
        uint32_t col_ic = !d->online ? C_DIM : alert ? C_WARN : A_HUB;
        lv_obj_t *ib = ui_box(t, 14, 18, 56, 56);
        lv_obj_set_style_radius(ib, 28, 0);
        lv_obj_set_style_bg_color(ib, ui_mix(C_CARD, col_ic, 22), 0);
        lv_obj_set_style_bg_opa(ib, LV_OPA_COVER, 0);
        lv_obj_center(ui_label(ib, &icon_32, col_ic, mesh_icon(d->kind)));
        lv_obj_t *nm = ui_text_at(t, 84, 12, &font_m, C_TEXT, d->name);
        lv_label_set_long_mode(nm, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(nm, 190, 24);
        value_text(d, b, sizeof b);
        ui_text_at(t, 84, 38, &font_l, alert ? C_WARN : d->online ? C_TEXT : C_DIM, b);
        if (d->battery >= 0) snprintf(b, sizeof b, "%s  \xC2\xB7  %d%%", d->room, d->battery);
        else snprintf(b, sizeof b, "%s", d->room);
        ui_text_at(t, 84, 68, &font_s, d->battery >= 0 && d->battery < 20 ? C_BAD : C_DIM, b);
        lv_obj_t *badge = ui_pill(t, 0, 10, d->thread ? "Thread" : "Zigbee", A_HUB, C_MUTED);
        lv_obj_align(badge, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
    }
}

static void tick(void) {
    mesh_info_t mi;
    svc_mesh_info(&mi);
    char b[64];
    if (mi.join_left_s > 0) snprintf(b, sizeof b, T("Pairing open: %d s. Reset the device now."), mi.join_left_s);
    else snprintf(b, sizeof b, "%s", T("Opens pairing for 2 minutes"));
    ui_set_text(l_join, b);
    lv_obj_set_style_text_color(l_join, lv_color_hex(mi.join_left_s > 0 ? A_HUB : C_DIM), 0);
}

static void build(lv_obj_t *body) {
    s_root = ui_box(body, 0, 0, BODY_W, ui_body_h());
    rebuild();
}

const app_t APP_HUB = {"hub", N_("Zigbee hub"), IC_RADIO, N_("Zigbee and Thread sensors, bulbs and plugs, no extra hub"),
                       A_HUB, build, tick, false, false};
