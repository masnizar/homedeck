// Markets, Status — three read-only information screens.
#include <stdio.h>
#include <string.h>
#include "ui.h"

// ---------- Markets ----------
static void market_build(lv_obj_t *body) {
    quote_t q[6];
    int n = svc_quotes(q, 6);
    if (!n) ui_text_at(body, 40, 40, &font_l, C_MUTED, T("No market data source set yet."));
    for (int i = 0; i < n; i++) {
        int col = i % 3, row = i / 3;
        lv_obj_t *c = ui_card(body, 24 + col * 300, 8 + row * 236, 288, 224);
        ui_text_at(c, 20, 16, &font_m, C_MUTED, q[i].name);
        char b[40];
        float p = q[i].price;
        if (p >= 1000) snprintf(b, sizeof b, "%.0f", p);
        else if (p >= 10) snprintf(b, sizeof b, "%.2f", p);
        else snprintf(b, sizeof b, "%.4f", p);
        ui_text_at(c, 20, 44, &font_xl, C_TEXT, b);
        if (q[i].unit[0]) ui_text_at(c, 20, 90, &font_s, C_DIM, q[i].unit);
        bool up = q[i].change_pct >= 0;
        snprintf(b, sizeof b, "%s %.2f%%", up ? "+" : "", q[i].change_pct);
        lv_obj_t *pc = ui_pill(c, 0, 52, b, up ? C_GOOD : C_BAD, up ? C_GOOD : C_BAD);
        lv_obj_align(pc, LV_ALIGN_TOP_RIGHT, -16, 52);
        ui_sparkline(c, 20, 118, 248, 80, q[i].hist, 30, up ? C_GOOD : C_BAD);
        ui_text_at(c, 20, 196, &font_s, C_DIM, T("30 days"));
    }
}

const app_t APP_MARKET = {"markets", N_("Markets"), IC_TRENDING_UP, N_("Gold, ringgit rates, KLCI and crypto with 30-day lines"),
                          A_MARKET, market_build, NULL, false, false};

// ---------- Status ----------
static lv_obj_t *s_val[12];

static void status_build(lv_obj_t *body) {
    static const char *names[12] = {"Wi-Fi", N_("Signal"), N_("IP address"), "Ethernet", N_("Uptime"), N_("Time sync"),
                                    N_("Internal RAM free"), N_("PSRAM free"), N_("Chip temperature"), N_("Board"), N_("Display"), "Firmware"};
    static const char *icons[12] = {IC_WIFI, IC_ACTIVITY, IC_GLOBE, IC_ETHERNET_PORT, IC_POWER, IC_CLOCK,
                                    IC_CPU, IC_HARD_DRIVE, IC_THERMOMETER, IC_CPU, IC_LAYOUT_GRID, IC_STAR};
    for (int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        lv_obj_t *c = ui_card(body, 24 + col * 300, 8 + row * 130, 288, 118);
        ui_icon_at(c, 18, 18, &icon_22, A_STATUS, icons[i]);
        ui_text_at(c, 50, 16, &font_s, C_MUTED, names[i]);
        s_val[i] = ui_text_at(c, 18, 52, &font_l, C_TEXT, "");
        lv_label_set_long_mode(s_val[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(s_val[i], 256, 34);
    }
}

static void status_tick(void) {
    netstat_t n;
    svc_netstat(&n);
    char b[64];
    ui_set_text(s_val[0], n.wifi_up ? svc_settings()->wifi_ssid : T("not connected"));
    snprintf(b, sizeof b, "%d dBm  %s", n.rssi, n.rssi > -60 ? T("good") : n.rssi > -72 ? T("fair") : T("weak"));
    ui_set_text(s_val[1], n.wifi_up ? b : "-");
    ui_set_text(s_val[2], n.ip[0] ? n.ip : "-");
    ui_set_text(s_val[3], n.eth_up ? T("link up, 100 Mbit/s") : T("no cable"));
    snprintf(b, sizeof b, T("%ud %uh %02um"), (unsigned)(n.uptime_s / 86400), (unsigned)(n.uptime_s / 3600 % 24), (unsigned)(n.uptime_s / 60 % 60));
    ui_set_text(s_val[4], b);
    ui_set_text(s_val[5], svc_time_valid() ? "NTP ok" : T("waiting for NTP"));
    snprintf(b, sizeof b, "%u KB", (unsigned)(n.heap_free / 1024));
    ui_set_text(s_val[6], b);
    snprintf(b, sizeof b, "%.1f / %.0f MB", n.psram_free / 1048576.0, n.psram_total / 1048576.0);
    ui_set_text(s_val[7], b);
    snprintf(b, sizeof b, "%.1f\xC2\xB0" "C", n.cpu_temp);
    ui_set_text(s_val[8], b);
    ui_set_text(s_val[9], "JC1060F570C, ESP32-S31");
    ui_set_text(s_val[10], "7\" 1024x600, GT911");
    ui_set_text(s_val[11], "HomeDeck 0.3.0");
}

const app_t APP_STATUS = {"status", "Status", IC_ACTIVITY, N_("Wi-Fi, Ethernet, memory, temperature and uptime"),
                          A_STATUS, status_build, status_tick, false, false};
