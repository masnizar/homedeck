// Simulator stand-in for svc.h: sample data that moves with the clock, no network.
// The platform main sets sim_utc (seconds) and sim_ms before every LVGL frame.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "svc.h"

int64_t sim_utc;
uint32_t sim_ms;

static bool s_ap;
static int64_t s_time_off;
int64_t svc_now(void) { return sim_utc + s_time_off; }
bool svc_time_valid(void) { return true; }

static settings_t s_set = {
    .setup_done = true, .country = COUNTRY_MY, .state = 13, .city = "Kuala Lumpur", .lat = 3.139, .lon = 101.687,
    .tz_min = 480, .prayer_method = 0, .fajr_deg10 = 180, .isha_deg10 = 180, .asr_factor = 1, .ihtiyat_min = 2,
    .hijri_adj = 0, .screen_dir = 300, .adhan = {true, false, true, true, true, true}, .brightness = 80, .h24 = true,
    .night_auto = true, .night_face = 0, .night_color = 0, .idle_photos = false, .azan_file = 0, .azan_vol = 70,
    .azan_subuh_vol = 35, .azan_pre_min = 10, .quran_reciter = 0, .quran_vol = 60, .quran_next = true,
    .voice_on = true, .aq_alert = 150, .phone_access = true, .wifi_ssid = "HomeNet-5G",
    .ha_url = "http://192.168.0.30:8123", .ha_token = "sample",
    .watch = "Router=192.168.0.1:80;ESXi=https://192.168.0.20;SAP=http://192.168.0.50:8000/sap/public/ping;"
             "NAS=192.168.0.21:5000;Internet=1.1.1.1:53;Printer=192.168.0.31:631",
    .family = {"Ayah", "Ibu", "Aisyah", "Adam"},
    .school = {"jakarta", "imas", "spectrum"},
    .alarm = {{true, 0x3E, -1, 6 * 60 + 15, 0, ALARM_CHIME, "School days"},
              {true, 0x7F, PR_FAJR, 0, -20, ALARM_AZAN, "Tahajjud"},
              {false, 0x41, -1, 8 * 60, 0, ALARM_CHIME, "Weekend"}},
    .voice_wake = 0, .voice_engine = SPEECH_OFFLINE,   // Jakarta state schools + IMAS + Spectrum (three children, three schools)
};
settings_t *svc_settings(void) { return &s_set; }
void svc_settings_save(void) {}

void svc_netstat(netstat_t *o) {
    memset(o, 0, sizeof *o);
    o->wifi_up = true;
    o->eth_up = false;
    o->rssi = -54 + (int)(sim_ms / 3000 % 5) - 2;
    strcpy(o->ip, "192.168.0.42");
    o->ap_on = s_ap;
    strcpy(o->ap_ssid, "HomeDeck-4F2A");
    strcpy(o->ap_pass, "58214937");
    strcpy(o->ap_ip, "192.168.4.1");
    o->uptime_s = 3 * 86400 + 7 * 3600 + 12 * 60 + sim_ms / 1000;
    o->heap_free = 182 * 1024;
    o->psram_total = 16 * 1024 * 1024;
    o->psram_free = 11 * 1024 * 1024 + 300 * 1024;
    o->cpu_temp = 47.5f;
}

// ---------- weather: a typical December day in Kuala Lumpur ----------
static weather_t s_wx;
const weather_t *svc_weather(void) {
    dt_t t = now_local();
    s_wx.valid = true;
    s_wx.updated = sim_utc - 600;
    for (int i = 0; i < 24; i++) {
        int h = (t.h + i) % 24;
        float x = (h - 15) / 24.0f * 6.2832f;
        s_wx.hourly_temp[i] = 27.5f + 5.0f * cosf(x);
        s_wx.hourly_rain[i] = h >= 14 && h <= 19 ? 55 + (h % 3) * 12 : h == 13 ? 40 : h >= 20 ? 25 : 8;
        s_wx.hourly_code[i] = h >= 15 && h <= 18 ? 95 : h >= 13 && h < 20 ? 80 : h >= 7 && h < 19 ? 2 : 1;
    }
    s_wx.temp = s_wx.hourly_temp[0];
    s_wx.feels = s_wx.temp + 3.5f;
    s_wx.code = s_wx.hourly_code[0];
    s_wx.humidity = 74;
    s_wx.wind_kmh = 9;
    s_wx.uv = t.h >= 11 && t.h <= 15 ? 9 : 4;
    static const int code[7] = {95, 80, 2, 95, 61, 80, 3};
    static const float hi[7] = {32, 33, 33, 31, 30, 32, 33}, lo[7] = {24, 24, 25, 24, 23, 24, 24};
    static const int rain[7] = {80, 60, 20, 85, 90, 55, 30};
    for (int i = 0; i < 7; i++) {
        s_wx.day_code[i] = code[i];
        s_wx.day_hi[i] = hi[i];
        s_wx.day_lo[i] = lo[i];
        s_wx.day_rain[i] = rain[i];
    }
    s_wx.sunrise_min = 7 * 60 + 9;
    s_wx.sunset_min = 19 * 60 + 8;
    return &s_wx;
}

// ---------- air quality: a hazy afternoon that clears at night ----------
static air_t s_air;
const air_t *svc_air(void) {
    dt_t t = now_local();
    s_air.valid = true;
    s_air.updated = sim_utc - 1200;
    for (int i = 0; i < 24; i++) {
        int h = (t.h + i) % 24;
        float x = (h - 16) / 24.0f * 6.2832f;
        s_air.hourly_pm25[i] = 34 + 18 * cosf(x);
        int a = (int)(s_air.hourly_pm25[i] * 2.4f + 18);
        s_air.hourly_aqi[i] = a;
    }
    s_air.aqi = s_air.hourly_aqi[0];
    s_air.pm25 = s_air.hourly_pm25[0];
    s_air.pm10 = s_air.pm25 * 1.5f;
    s_air.o3 = 62;
    s_air.no2 = 18;
    static const int day[4] = {0, 128, 96, 74};
    s_air.day_max_aqi[0] = 142;
    for (int i = 1; i < 4; i++) s_air.day_max_aqi[i] = day[i];
    return &s_air;
}

// ---------- holidays: the simulator has only the built-in table ----------
int svc_holidays_extra(const struct holiday **out) { *out = NULL; return 0; }
int svc_schools_download(const school_t **out) { *out = NULL; return 0; }   // the built-in list
const char *svc_schools_updated(void) { return NULL; }
const char *svc_school_text(void) {   // what the phone page would hold
    return "2026-12-19 2027-01-03 Year-end holidays\n2027-02-05 Chinese New Year Eve\n2027-03-06 2027-03-14 Term break\n";
}

// ---------- Wi-Fi, hotspot, manual time ----------
static int s_wstate = WIFI_CONNECTED;
static uint32_t s_wsince;
int svc_wifi_scan(wifi_ap_t *o, int max) {
    if (!o) return 6;
    static const wifi_ap_t A[] = {{"HomeNet-5G", -48, true}, {"HomeNet", -55, true}, {"Rumah_Atas", -63, true},
                                  {"TP-Link_4F2A", -71, true}, {"Guest", -74, false}, {"unifi-home", -80, true}};
    int n = 6 < max ? 6 : max;
    memcpy(o, A, sizeof A[0] * n);
    return n;
}
void svc_wifi_connect(const char *ssid, const char *pw) {
    (void)pw;
    snprintf(s_set.wifi_ssid, sizeof s_set.wifi_ssid, "%s", ssid);
    s_wstate = WIFI_CONNECTING;
    s_wsince = sim_ms;
}
int svc_wifi_state(void) {
    if (s_wstate == WIFI_CONNECTING && sim_ms - s_wsince > 2500) s_wstate = WIFI_CONNECTED;
    return s_wstate;
}
void svc_hotspot(bool on) { s_ap = on; }
void svc_set_time(int64_t utc) { s_time_off += utc - svc_now(); }

// ---------- home control ----------
static hdev_t s_dev[] = {
    {"light.living", "Living room", "Living", DEV_LIGHT, true, 80},
    {"light.kitchen", "Kitchen", "Kitchen", DEV_LIGHT, false, 100},
    {"light.porch", "Porch", "Outside", DEV_LIGHT, true, 100},
    {"climate.bedroom", "Bedroom AC", "Bedroom", DEV_AC, true, 24},
    {"fan.living", "Ceiling fan", "Living", DEV_FAN, true, 3},
    {"switch.water_heater", "Water heater", "Bath", DEV_PLUG, false, 0},
    {"cover.living", "Blinds", "Living", DEV_BLIND, true, 60},
    {"lock.front", "Front door", "Entry", DEV_LOCK, true, 0},
    {"scene.movie", "Movie night", "Scene", DEV_SCENE, false, 0},
    {"scene.good_night", "Good night", "Scene", DEV_SCENE, false, 0},
    {"sensor.temp", "Indoor", "Living", DEV_SENSOR, true, 274},
    {"sensor.hum", "Humidity", "Living", DEV_SENSOR, true, 680},
};
#define NDEV ((int)(sizeof s_dev / sizeof s_dev[0]))
int svc_home_list(hdev_t *o, int max) {
    int n = NDEV < max ? NDEV : max;
    memcpy(o, s_dev, sizeof(hdev_t) * n);
    return n;
}
void svc_home_toggle(const char *id) {
    for (int i = 0; i < NDEV; i++)
        if (!strcmp(s_dev[i].id, id)) s_dev[i].on = !s_dev[i].on;
}
void svc_home_set(const char *id, int v) {
    for (int i = 0; i < NDEV; i++)
        if (!strcmp(s_dev[i].id, id)) s_dev[i].value = v;
}

// ---------- tennis today: sample matches around the simulated clock (fictional players) ----------
static void tm_set(tmatch_t *m, const char *tour, const char *ev, const char *rd, const char *court,
                   const char *a, int sa, const char *b, int sb, int state, int64_t start, const char *score) {
    memset(m, 0, sizeof *m);
    snprintf(m->tour, sizeof m->tour, "%s", tour);
    snprintf(m->event, sizeof m->event, "%s", ev);
    snprintf(m->round, sizeof m->round, "%s", rd);
    snprintf(m->court, sizeof m->court, "%s", court);
    snprintf(m->name[0], sizeof m->name[0], "%s", a);
    snprintf(m->name[1], sizeof m->name[1], "%s", b);
    m->seed[0] = sa;
    m->seed[1] = sb;
    m->state = state;
    m->start = start;
    m->winner = -1;
    for (int s = 0; s < 5; s++) m->sets[0][s] = m->sets[1][s] = -1;
    // score "6-4 3-6 7-5": games of player 1 - player 2 per set
    int k = 0, x, y, n;
    while (k < 5 && sscanf(score, "%d-%d%n", &x, &y, &n) == 2) {
        m->sets[0][k] = x;
        m->sets[1][k] = y;
        k++;
        score += n;
    }
    if (state == TM_FINAL) {
        int w0 = 0, w1 = 0;
        for (int s = 0; s < k; s++) { if (m->sets[0][s] > m->sets[1][s]) w0++; else w1++; }
        m->winner = w0 > w1 ? 0 : 1;
    }
}

int svc_tennis_today(tmatch_t *o, int max, int64_t *updated) {
    if (max < 9) return 0;
    *updated = sim_utc - (int64_t)(sim_ms / 1000 % 60);
    int64_t h = sim_utc - sim_utc % 3600;
    int g = (int)(sim_ms / 40000 % 6);   // the live matches move one game every 40 s
    char live1[32], live2[32];
    snprintf(live1, sizeof live1, "6-4 3-6 %d-%d", 2 + g / 2, 1 + (g + 1) / 2);
    snprintf(live2, sizeof live2, "7-6 %d-%d", 3 + (g + 1) / 2, 2 + g / 2);
    int n = 0;
    tm_set(&o[n++], "ATP", "Indoor Finals", "Semifinal", "Centre Court", "Lucas Moreau", 2, "Kenji Arai", 6, TM_LIVE, h - 5400, live1);
    tm_set(&o[n++], "WTA", "Hard Court Open", "Quarterfinal", "Court 1", "Elena Novak", 1, "Mia Lindqvist", 0, TM_LIVE, h - 3600, live2);
    tm_set(&o[n++], "ATP", "Indoor Finals", "Semifinal", "Centre Court", "Tomas Ribeiro", 1, "Daniel Hart", 4, TM_SCHEDULED, h + 2 * 3600 + 1800, "");
    tm_set(&o[n++], "WTA", "Hard Court Open", "Quarterfinal", "Court 1", "Sofia Marin", 3, "Hana Sato", 7, TM_SCHEDULED, h + 4 * 3600, "");
    tm_set(&o[n++], "WTA", "Hard Court Open", "Doubles QF", "Court 2", "Kim / Okafor", 2, "Berg / Duval", 0, TM_SCHEDULED, h + 6 * 3600, "");
    tm_set(&o[n++], "ATP", "Indoor Finals", "Group B", "Centre Court", "Kenji Arai", 6, "Marco Vitale", 3, TM_FINAL, h - 9 * 3600, "4-6 6-3 6-2");
    tm_set(&o[n++], "ATP", "Indoor Finals", "Group A", "Centre Court", "Lucas Moreau", 2, "Ivan Petrov", 7, TM_FINAL, h - 11 * 3600, "7-6 6-4");
    tm_set(&o[n++], "WTA", "Hard Court Open", "Round of 16", "Court 1", "Elena Novak", 1, "Grace Mensah", 0, TM_FINAL, h - 20 * 3600, "6-2 6-1");
    tm_set(&o[n++], "WTA", "Hard Court Open", "Round of 16", "Court 2", "Lea Fischer", 0, "Mia Lindqvist", 0, TM_FINAL, h - 22 * 3600, "6-7 6-4 3-6");
    return n;
}

// ---------- markets: deterministic sample walks (labelled "sample" in the app) ----------
static float walk(int seed, int i) {
    // deterministic random walk with a little drift
    uint32_t r = 2166136261u ^ (uint32_t)seed * 16777619u;
    float v = 0;
    for (int k = 0; k <= i; k++) {
        r = r * 1664525u + 1013904223u;
        v += ((int)((r >> 8) % 2001) - 1000) / 1000.0f * 0.9f + 0.05f;
    }
    return v;
}
int svc_quotes(quote_t *o, int max) {
    static const struct { const char *s, *n, *u; float base, scale; } q[] = {
        {"XAU", "Gold 999", "RM/g", 452, 6}, {"USDMYR", "USD / MYR", "", 4.21f, 0.02f},
        {"SGDMYR", "SGD / MYR", "", 3.24f, 0.015f}, {"IDRMYR", "MYR / 1000 IDR", "", 0.262f, 0.002f},
        {"KLCI", "FBM KLCI", "pts", 1648, 9}, {"BTC", "Bitcoin", "USD", 98400, 1800},
    };
    int n = 0;
    for (int i = 0; i < 6 && n < max; i++, n++) {
        quote_t *x = &o[n];
        snprintf(x->sym, sizeof x->sym, "%s", q[i].s);
        snprintf(x->name, sizeof x->name, "%s", q[i].n);
        snprintf(x->unit, sizeof x->unit, "%s", q[i].u);
        for (int d = 0; d < 30; d++) x->hist[d] = q[i].base + walk(i + 2, d) * q[i].scale;
        x->price = x->hist[29];
        x->change_pct = (x->hist[29] - x->hist[28]) / x->hist[28] * 100;
    }
    return n;
}

// ---------- Zigbee / Thread ----------
static mesh_dev_t s_mesh[] = {
    {"Living temperature", "Living", MESH_TEMP, false, true, 78, 276, 200, 40},
    {"Front door", "Entry", MESH_DOOR, false, true, 64, 0, 180, 300},
    {"Kitchen window", "Kitchen", MESH_DOOR, false, true, 12, 1, 150, 90},
    {"Hallway motion", "Hall", MESH_MOTION, false, true, 88, 0, 170, 25},
    {"Bedroom bulb", "Bedroom", MESH_BULB, true, true, -1, 60, 230, 5},
    {"Washer plug", "Laundry", MESH_PLUG, false, true, -1, 412, 210, 8},
    {"Under the sink", "Kitchen", MESH_LEAK, false, true, 91, 0, 140, 600},
    {"Desk button", "Study", MESH_BUTTON, true, false, 55, 0, 0, 86400},
};
#define NMESH ((int)(sizeof s_mesh / sizeof s_mesh[0]))
static uint32_t s_join_until;
int svc_mesh_list(mesh_dev_t *o, int max) {
    int n = NMESH < max ? NMESH : max;
    memcpy(o, s_mesh, sizeof(mesh_dev_t) * n);
    o[3].value = sim_ms / 7000 % 3 == 0;  // motion comes and goes
    return n;
}
void svc_mesh_info(mesh_info_t *o) {
    memset(o, 0, sizeof *o);
    o->zigbee_up = o->thread_up = true;
    o->channel = 15;
    o->pan_id = 0x1A62;
    strcpy(o->thread_name, "HomeDeck-TH");
    strcpy(o->role, "Leader");
    o->join_left_s = s_join_until > sim_ms ? (int)((s_join_until - sim_ms) / 1000) : 0;
}
void svc_mesh_permit_join(int s) { s_join_until = sim_ms + s * 1000; }
void svc_mesh_toggle(int i) {
    if (i < 0 || i >= NMESH) return;
    if (s_mesh[i].kind == MESH_BULB) s_mesh[i].value = s_mesh[i].value ? 0 : 60;
    if (s_mesh[i].kind == MESH_PLUG) s_mesh[i].value = s_mesh[i].value ? 0 : 412;
}

// ---------- voice: each tap of the microphone "hears" the next phrase of a script ----------
static const char *VOICE_SCRIPT[] = {"set alarm for six thirty", "turn off the living room light", "next prayer",
                                     "weather today", "set timer for ten minutes", "play surah yasin", "add milk to the shopping list",
                                     "when is the school holiday", "air quality", "wake me up thirty minutes before subuh",
                                     "when is my alarm", "turn on the living room light"};
static uint32_t s_vstart;
static int s_vnext, s_vtaken = 1;
void svc_voice(voice_t *o) {
    memset(o, 0, sizeof *o);
    uint32_t t = s_vstart ? sim_ms - s_vstart : 999999;
    if (t < 2200) { o->state = VOICE_LISTEN; o->level = 30 + (int)(sim_ms * 7 % 60); }
    else if (t < 3000) o->state = VOICE_THINK;
    else if (t < 6000) o->state = VOICE_SPEAK;
    else o->state = VOICE_IDLE;
}
void svc_voice_start(void) {
    if (s_vstart && sim_ms - s_vstart < 3000) return;
    s_vstart = sim_ms ? sim_ms : 1;
    s_vtaken = 0;
}
bool svc_voice_take(char *text, int max) {
    if (s_vtaken || !s_vstart || sim_ms - s_vstart < 3000) return false;
    s_vtaken = 1;
    snprintf(text, max, "%s", VOICE_SCRIPT[s_vnext++ % (int)(sizeof VOICE_SCRIPT / sizeof VOICE_SCRIPT[0])]);
    return true;
}

// ---------- azan player ----------
static uint32_t s_azan_start;
static int s_azan_file = -1;
int svc_azan_files(char names[][32], int max) {
    static const char *f[] = {"Azan Makkah", "Azan Madinah", "Azan Subuh", "Azan short (1 min)"};
    int n = 4 < max ? 4 : max;
    for (int i = 0; i < n; i++) snprintf(names[i], 32, "%s", f[i]);
    return n;
}
void svc_azan_play(int file, int vol) { (void)vol; s_azan_file = file; s_azan_start = sim_ms; }
int svc_azan_progress(void) {
    if (s_azan_file < 0) return -1;
    uint32_t t = sim_ms - s_azan_start;
    if (t > 30000) { s_azan_file = -1; return -1; }  // previews run 30 s in the simulator
    return (int)(t * 100 / 30000);
}

// ---------- network watch ----------
int svc_watch(watch_t *o, int max) {
    // sample answer times and states for the entries in settings.watch (parsed like on the device)
    static const struct { int base; bool down; int ago; } W[] = {
        {2, false, 9 * 86400}, {3, false, 21 * 86400}, {14, false, 4 * 3600},
        {4, false, 3 * 86400}, {9, false, 86400}, {5, true, 47 * 60},
    };
    char cfg[sizeof s_set.watch], *save = NULL;
    snprintf(cfg, sizeof cfg, "%s", s_set.watch);
    int n = 0;
    for (char *it = strtok_r(cfg, ";", &save); it && n < max && n < 6; it = strtok_r(NULL, ";", &save))
        if (watch_parse(it, &o[n])) n++;
    for (int i = 0; i < n; i++) {
        watch_t *x = &o[i];
        x->up = !W[i].down;
        x->since = sim_utc - W[i].ago;
        uint32_t r = 2166136261u ^ (uint32_t)i * 977u ^ (sim_ms / 5000);
        for (int k = 0; k < 30; k++) {
            r = r * 1664525u + 1013904223u;
            int v = W[i].base + (int)((r >> 10) % (W[i].base + 3));
            if (W[i].down && k >= 25) v = -1;
            if (i == 2 && k == 11) v = -1;   // one dropped check on SAP
            x->hist[k] = v;
        }
        x->ms = x->up ? x->hist[29] : -1;
    }
    return n;
}

// ---------- speed test: a made-up run of about 20 s (ping 2 s, download 9 s, upload 9 s) ----------
static speed_t s_speed;
static bool s_speed_on;
static uint32_t s_speed_t0;
static void speed_seed(void) {   // three earlier tests, so the history is not empty
    static const speed_result_t H[] = {
        {-2 * 3600, 11.2f, 2.1f, 47.6f, 21.9f}, {-26 * 3600, 12.8f, 3.4f, 44.1f, 20.3f}, {-3 * 86400, 10.4f, 1.8f, 49.0f, 22.7f}};
    for (int i = 0; i < 3; i++) {
        s_speed.hist[i] = H[i];
        s_speed.hist[i].when = sim_utc + H[i].when;
    }
    s_speed.nhist = 3;
    snprintf(s_speed.server, sizeof s_speed.server, "KUL");
}
void svc_speed_start(void) {
    if (s_speed_on) return;
    if (!s_speed.nhist) speed_seed();
    s_speed_on = true;
    s_speed_t0 = sim_ms;
    memset(&s_speed.cur, 0, sizeof s_speed.cur);
    s_speed.cur.when = sim_utc;
    s_speed.err = SPEED_ERR_NONE;
}
void svc_speed(speed_t *o) {
    if (!s_speed.nhist) speed_seed();
    if (s_speed_on) {
        uint32_t t = sim_ms - s_speed_t0;
        float w = 0.85f + 0.15f * sinf((float)t / 370.0f) * sinf((float)t / 1130.0f);   // a speed that moves a little
        speed_result_t *c = &s_speed.cur;
        if (t < 2000) {
            s_speed.state = SPEED_PING;
            s_speed.now_mbps = 0;
        } else if (t < 11000) {
            s_speed.state = SPEED_DOWN;
            c->ping_ms = 11.6f, c->jitter_ms = 2.4f;
            float ramp = t < 3500 ? (float)(t - 2000) / 1500.0f : 1.0f;
            s_speed.now_mbps = 48.3f * ramp * w;
        } else if (t < 20000) {
            s_speed.state = SPEED_UP;
            c->down_mbps = 46.8f;
            float ramp = t < 12500 ? (float)(t - 11000) / 1500.0f : 1.0f;
            s_speed.now_mbps = 22.4f * ramp * w;
        } else {
            c->up_mbps = 21.5f;
            s_speed.state = SPEED_DONE;
            s_speed.now_mbps = 0;
            s_speed_on = false;
            memmove(&s_speed.hist[1], &s_speed.hist[0], sizeof s_speed.hist[0] * (SPEED_HIST - 1));
            s_speed.hist[0] = *c;
            if (s_speed.nhist < SPEED_HIST) s_speed.nhist++;
        }
        s_speed.pct = t >= 20000 ? 100 : (int)(t / 200);
    }
    *o = s_speed;
}

void svc_beep(int kind) { (void)kind; }

// ---------- photo frame: painted sample landscapes (no real photos in the simulator) ----------
#define PW 512
#define PH 300
typedef struct { uint32_t sky_top, sky_low, sun, hill[3]; float sun_x, sun_y, sun_r; bool water, night; const char *cap; } scene_t;
static const scene_t SCENES[] = {
    {0x1E2A5A, 0xF59E6B, 0xFFE3A3, {0x5B3A5E, 0x3A2747, 0x1E1630}, 0.68f, 0.62f, 26, true, false, "Langkawi, June 2026"},
    {0x5FA8E8, 0xCDE8F7, 0xFFFFFF, {0x7FAF6A, 0x4F8A4A, 0x2E5E33}, 0.22f, 0.20f, 18, false, false, "Cameron Highlands"},
    {0x0B1026, 0x24305E, 0xF4F1DE, {0x1B2440, 0x121A31, 0x0A0F1F}, 0.78f, 0.22f, 16, false, true, "Night at Genting"},
    {0xF2B880, 0xF7DDB0, 0xFFF4D6, {0xD9925A, 0xB86B3C, 0x8A4A26}, 0.30f, 0.38f, 30, false, false, "Holiday drive, Perlis"},
    {0x6CB8E6, 0xBFE3F2, 0xFFFFFF, {0x2F8F83, 0x1F6F66, 0x13504A}, 0.80f, 0.18f, 20, true, false, "Port Dickson, Hari Raya"},
    {0x9B6FB0, 0xF7A8A0, 0xFFE0C2, {0x6B4C7A, 0x4A3560, 0x2D2140}, 0.50f, 0.55f, 34, true, false, "Putrajaya lake, evening"},
};
#define NSCENE 6
static uint16_t *s_pbuf[2];
static int s_pidx[2] = {-1, -1}, s_pnext;

static uint16_t rgb565(float r, float g, float b) {
    if (r < 0) r = 0; if (r > 255) r = 255; if (g < 0) g = 0; if (g > 255) g = 255; if (b < 0) b = 0; if (b > 255) b = 255;
    return (uint16_t)(((int)r >> 3) << 11 | ((int)g >> 2) << 5 | ((int)b >> 3));
}
#define CR(c) ((float)((c) >> 16 & 255))
#define CG(c) ((float)((c) >> 8 & 255))
#define CB(c) ((float)((c) & 255))

static void paint(uint16_t *px, const scene_t *s, int seed) {
    float ridge[3][PW];
    for (int l = 0; l < 3; l++)
        for (int x = 0; x < PW; x++) {
            float fx = x / (float)PW, base = 0.52f + l * 0.12f + (s->water ? -0.04f : 0);
            ridge[l][x] = PH * (base - 0.07f * sinf(fx * (3 + l * 2.1f) + seed + l) - 0.035f * sinf(fx * (11 + l * 3) + seed * 2.3f)
                                - 0.012f * sinf(fx * 37 + l));
        }
    float sx = s->sun_x * PW, sy = s->sun_y * PH, horizon = s->water ? PH * 0.74f : PH;
    for (int y = 0; y < PH; y++)
        for (int x = 0; x < PW; x++) {
            float ty = y / (float)PH, r, g, b;
            int yy = y;
            bool refl = s->water && y > horizon;
            if (refl) yy = (int)(2 * horizon - y);   // mirror image in the water
            float t = yy / (float)PH;
            r = CR(s->sky_top) + (CR(s->sky_low) - CR(s->sky_top)) * t;
            g = CG(s->sky_top) + (CG(s->sky_low) - CG(s->sky_top)) * t;
            b = CB(s->sky_top) + (CB(s->sky_low) - CB(s->sky_top)) * t;
            float d = sqrtf((x - sx) * (x - sx) + (yy - sy) * (yy - sy));
            float glow = expf(-d / (s->sun_r * 3.2f)) * (s->night ? 0.25f : 0.55f);
            r += (CR(s->sun) - r) * glow; g += (CG(s->sun) - g) * glow; b += (CB(s->sun) - b) * glow;
            if (d < s->sun_r) { r = CR(s->sun); g = CG(s->sun); b = CB(s->sun); }
            if (s->night && ((x * 7919 + yy * 104729 + seed) % 997) == 0 && yy < PH * 0.5f) { r = g = b = 235; }
            for (int l = 0; l < 3; l++)
                if (yy > ridge[l][x]) {
                    float shade = 1.0f - (yy - ridge[l][x]) / (PH * 0.9f) * 0.4f;
                    r = CR(s->hill[l]) * shade; g = CG(s->hill[l]) * shade; b = CB(s->hill[l]) * shade;
                }
            if (refl) {   // darker, a little blue, with ripples
                float rip = 0.82f + 0.08f * sinf(y * 1.7f + x * 0.05f);
                r *= rip * 0.85f; g *= rip * 0.9f; b = b * rip * 0.95f + 12;
            }
            (void)ty;
            static const float BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
            float dth = (BAYER[y & 3][x & 3] / 16.0f - 0.5f) * 8;   // ordered dither hides RGB565 banding
            px[y * PW + x] = rgb565(r + dth, g + dth / 2, b + dth);
        }
}

static int s_g_state = 3;
static uint32_t s_g_since;
void svc_photo_info(photo_info_t *o) {
    memset(o, 0, sizeof *o);
    uint32_t t = sim_ms - s_g_since;
    if (s_g_state == 1 && t > 9000) { s_g_state = 2; s_g_since = sim_ms; t = 0; }
    if (s_g_state == 2 && t > 9000) { s_g_state = 4; s_g_since = sim_ms; t = 0; }
    if (s_g_state == 4 && t > 5000) { s_g_state = 3; s_g_since = sim_ms; }
    o->google_state = s_g_state;
    o->sd_count = 2;
    o->google_count = 4;
    o->count = NSCENE;
    o->synced = sim_utc - 2 * 3600;
    if (s_g_state == 1) {
        snprintf(o->google_url, sizeof o->google_url, "https://www.google.com/device");
        snprintf(o->google_code, sizeof o->google_code, "SAMPLE-CODE");
    } else if (s_g_state == 2) {
        snprintf(o->google_url, sizeof o->google_url, "https://photos.google.com/");
    }
}
void svc_photo_google_start(void) { s_g_state = 1; s_g_since = sim_ms; }

bool svc_photo(int i, const uint16_t **px, int *w, int *h, char *cap, int cap_max) {
    if (i < 0 || i >= NSCENE) return false;
    int slot = s_pidx[0] == i ? 0 : s_pidx[1] == i ? 1 : -1;
    if (slot < 0) {
        slot = s_pnext;
        s_pnext ^= 1;
        if (!s_pbuf[slot]) s_pbuf[slot] = malloc(PW * PH * 2);
        if (!s_pbuf[slot]) return false;
        paint(s_pbuf[slot], &SCENES[i], i * 7 + 3);
        s_pidx[slot] = i;
    }
    *px = s_pbuf[slot];
    *w = PW;
    *h = PH;
    snprintf(cap, cap_max, "%s  \xC2\xB7  %s", SCENES[i].cap, i < 2 ? "SD card" : "Google Photos");
    return true;
}

// ---------- family board ----------
static fam_item_t s_fam[48];
static int s_nfam = -1;
static void fam_seed(void) {
    static const struct { int kind; const char *t; int who; bool done; int ago_min; } F[] = {
        {FAM_NOTE, "Kek dalam peti sejuk untuk petang ini, jangan habiskan dulu!", 1, false, 40},
        {FAM_NOTE, "Football practice moved to 5:30 pm on Thursday", 3, false, 180},
        {FAM_NOTE, "Plumber comes Saturday 10 am", 0, false, 26 * 60},
        {FAM_CHORE, "Take out the rubbish", 3, true, 300},
        {FAM_CHORE, "Water the plants", 2, false, 300},
        {FAM_CHORE, "Fold the laundry", 2, false, 300},
        {FAM_CHORE, "Wash the car", 0, false, 300},
        {FAM_CHORE, "Feed the cat", 3, true, 300},
        {FAM_SHOP, "Susu segar 2 L", 1, false, 90},
        {FAM_SHOP, "Telur 30 biji", 1, false, 90},
        {FAM_SHOP, "Roti gardenia", 2, true, 120},
        {FAM_SHOP, "Beras 10 kg", 0, false, 60 * 20},
        {FAM_SHOP, "Sabun pencuci pinggan", 1, false, 30},
        {FAM_SHOP, "Bawang merah", -1, false, 15},
    };
    s_nfam = 0;
    for (unsigned i = 0; i < sizeof F / sizeof F[0]; i++) {
        fam_item_t *x = &s_fam[s_nfam++];
        memset(x, 0, sizeof *x);
        x->kind = F[i].kind;
        snprintf(x->text, sizeof x->text, "%s", F[i].t);
        x->who = F[i].who;
        x->done = F[i].done;
        x->when = sim_utc - F[i].ago_min * 60;
    }
}
int svc_family_members(char names[][16], uint32_t *colors, int max) {
    static const uint32_t c[] = {0x6EA8FE, 0xF472B6, 0xFBBF24, 0x34D399};
    int k = 0;
    for (int i = 0; i < 4 && k < max; i++)
        if (s_set.family[i][0]) { snprintf(names[k], 16, "%s", s_set.family[i]); colors[k] = c[i]; k++; }
    return k;
}
int svc_family(fam_item_t *o, int max) {
    if (s_nfam < 0) fam_seed();
    int n = s_nfam < max ? s_nfam : max;
    memcpy(o, s_fam, sizeof *o * n);
    return n;
}
void svc_family_toggle(int i) { if (i >= 0 && i < s_nfam) s_fam[i].done = !s_fam[i].done; }
void svc_family_add(int kind, const char *text, int who) {
    if (s_nfam < 0) fam_seed();
    if (s_nfam >= 48) return;
    memmove(&s_fam[1], &s_fam[0], sizeof s_fam[0] * s_nfam);   // newest first
    s_nfam++;
    memset(&s_fam[0], 0, sizeof s_fam[0]);
    s_fam[0].kind = kind;
    snprintf(s_fam[0].text, sizeof s_fam[0].text, "%s", text);
    s_fam[0].who = who;
    s_fam[0].when = sim_utc;
}
void svc_family_clear(int kind) {
    int k = 0;
    for (int i = 0; i < s_nfam; i++)
        if (!(s_fam[i].kind == kind && (s_fam[i].done || kind == FAM_NOTE))) s_fam[k++] = s_fam[i];
    s_nfam = k;
}

// ---------- Quran player: a clock instead of audio ----------
static int q_surah, q_pos_ms_at_start;
static bool q_playing;
static uint32_t q_start_ms, q_sleep_until;
static int q_len(int s) { int a = SURAH[s - 1].ayahs; return 12 + a * (a < 20 ? 9 : 24); }
static int q_pos(void) { return q_pos_ms_at_start / 1000 + (q_playing ? (int)((sim_ms - q_start_ms) / 1000) : 0); }
void svc_quran(quran_t *o) {
    memset(o, 0, sizeof *o);
    if (q_sleep_until && sim_ms >= q_sleep_until) { q_sleep_until = 0; svc_quran_pause(true); }
    if (q_surah && q_playing && sim_ms - q_start_ms < 1200 && q_pos_ms_at_start == 0) o->loading = true;
    if (q_surah && q_pos() >= q_len(q_surah)) {
        if (svc_settings()->quran_next && q_surah < 114) svc_quran_play(q_surah + 1);
        else { q_playing = false; q_pos_ms_at_start = 0; }
    }
    o->surah = q_surah;
    o->playing = q_playing && !o->loading;
    o->pos_s = q_surah ? q_pos() : 0;
    o->len_s = q_surah && !o->loading ? q_len(q_surah) : 0;
    o->sleep_left_s = q_sleep_until ? (int)((q_sleep_until - sim_ms) / 1000) : 0;
}
void svc_quran_play(int s) {
    q_surah = s < 0 || s > 114 ? 0 : s;
    q_playing = q_surah != 0;
    q_pos_ms_at_start = 0;
    q_start_ms = sim_ms;
}
void svc_quran_pause(bool pause) {
    if (!q_surah || pause == !q_playing) return;
    if (pause) { q_pos_ms_at_start += (int)(sim_ms - q_start_ms); q_playing = false; }
    else { q_start_ms = sim_ms; q_playing = true; }
}
void svc_quran_sleep(int minutes) { q_sleep_until = minutes ? sim_ms + minutes * 60000u : 0; }
