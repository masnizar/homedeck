// Network module: Wi-Fi (station + own hotspot), NTP clock, Open-Meteo weather and air quality, public
// holidays after the built-in years, Home Assistant, network watch, tennis. One task does all fetching;
// the UI only copies the results under a mutex. Everything here is optional: without a network the
// display keeps running on its built-in data.
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "core.h"
#include "ui.h"
#include "device.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "nvs.h"

static const char *TAG = "net";
static SemaphoreHandle_t s_mx;
static esp_netif_t *s_netif;
static volatile bool s_up;

static weather_t s_wx;
static air_t s_air;
#define MAX_HD 16
static hdev_t s_hd[MAX_HD];
static int s_nhd;

typedef struct { char id[40]; char action[8]; int value; } cmd_t;
static cmd_t s_cmd[8];
static int s_ncmd;

#define LOCK() xSemaphoreTake(s_mx, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mx)

// ---------- Wi-Fi: the home network, plus an own hotspot so a phone can reach the display without it ----------
static esp_netif_t *s_ap_netif;
static volatile int s_wstate = WIFI_NONE;
static int s_fails;
static int64_t s_retry_ms;               // when the task tries the home network again (0 = not planned)
static bool s_ap, s_ap_auto;
static char s_ap_ssid[24], s_ap_pass[16];
#define MAX_AP 16
static wifi_ap_t s_scan[MAX_AP];
static int s_nscan;
static volatile bool s_scanning;
static int64_t s_scan_ms;

static int64_t ms_now(void) { return esp_timer_get_time() / 1000; }

static void nvs_str(const char *key, char *out, size_t n, bool write) {
    nvs_handle_t h;
    if (nvs_open("homedeck", write ? NVS_READWRITE : NVS_READONLY, &h) != ESP_OK) { if (!write) out[0] = 0; return; }
    if (write) { nvs_set_str(h, key, out); nvs_commit(h); }
    else if (nvs_get_str(h, key, out, &n) != ESP_OK) out[0] = 0;
    nvs_close(h);
}

static void hotspot(bool on, bool automatic) {
    if (on == s_ap) return;
    if (on) {
        wifi_config_t ac = {0};
        strlcpy((char *)ac.ap.ssid, s_ap_ssid, sizeof ac.ap.ssid);
        ac.ap.ssid_len = strlen(s_ap_ssid);
        strlcpy((char *)ac.ap.password, s_ap_pass, sizeof ac.ap.password);
        ac.ap.authmode = WIFI_AUTH_WPA2_PSK;
        ac.ap.max_connection = 4;
        ac.ap.channel = 6;   // follows the home network's channel once the station is connected
        esp_wifi_set_ps(WIFI_PS_NONE);
        esp_wifi_set_mode(WIFI_MODE_APSTA);
        esp_wifi_set_config(WIFI_IF_AP, &ac);
    } else {
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    }
    s_ap = on;
    s_ap_auto = on && automatic;
    ESP_LOGI(TAG, "hotspot %s %s", s_ap_ssid, on ? "on" : "off");
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (svc_settings()->wifi_ssid[0]) { s_wstate = WIFI_CONNECTING; esp_wifi_connect(); }
        else hotspot(true, true);   // nothing set up yet: phones can still reach the display
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_up = false;
        if (s_wstate == WIFI_CONNECTED) { s_wstate = WIFI_CONNECTING; s_fails = 0; }
        else if (s_wstate == WIFI_CONNECTING && ++s_fails >= 4) {
            s_wstate = WIFI_FAILED;   // wrong password or out of range: keep trying, slowly
            if (!s_ap) hotspot(true, true);
        }
        s_retry_ms = ms_now() + (s_wstate == WIFI_FAILED ? 30000 : 2000);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        uint16_t n = MAX_AP * 2;
        wifi_ap_record_t *r = calloc(n, sizeof *r);
        if (r && esp_wifi_scan_get_ap_records(&n, r) == ESP_OK) {
            LOCK();
            s_nscan = 0;
            for (int i = 0; i < n && s_nscan < MAX_AP; i++) {   // strongest first; one row per name
                if (!r[i].ssid[0]) continue;
                bool dup = false;
                for (int k = 0; k < s_nscan; k++) dup |= !strcmp(s_scan[k].ssid, (char *)r[i].ssid);
                if (dup) continue;
                wifi_ap_t *a = &s_scan[s_nscan++];
                strlcpy(a->ssid, (char *)r[i].ssid, sizeof a->ssid);
                a->rssi = r[i].rssi;
                a->secure = r[i].authmode != WIFI_AUTH_OPEN;
            }
            UNLOCK();
        }
        free(r);
        s_scanning = false;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_up = true;
        s_wstate = WIFI_CONNECTED;
        s_fails = 0;
        s_retry_ms = 0;
        if (s_ap_auto) hotspot(false, false);   // the home network works: the automatic hotspot goes
        ESP_LOGI(TAG, "got IP");
    }
}

bool net_wifi_up(void) { return s_up; }

int net_rssi(void) {
    wifi_ap_record_t ap;
    return s_up && esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

void net_ip(char out[16]) {
    out[0] = 0;
    esp_netif_ip_info_t ip;
    if (s_up && s_netif && esp_netif_get_ip_info(s_netif, &ip) == ESP_OK)
        snprintf(out, 16, IPSTR, IP2STR(&ip.ip));
}

void net_ap_info(netstat_t *o) {
    o->ap_on = s_ap;
    strlcpy(o->ap_ssid, s_ap_ssid, sizeof o->ap_ssid);
    strlcpy(o->ap_pass, s_ap_pass, sizeof o->ap_pass);
    esp_netif_ip_info_t ip;
    o->ap_ip[0] = 0;
    if (s_ap && s_ap_netif && esp_netif_get_ip_info(s_ap_netif, &ip) == ESP_OK)
        snprintf(o->ap_ip, sizeof o->ap_ip, IPSTR, IP2STR(&ip.ip));
}

// svc.h: the Settings screen and the setup wizard
int svc_wifi_scan(wifi_ap_t *o, int max) {
    if (!s_mx) return 0;
    if (o && !s_scanning && ms_now() - s_scan_ms > 8000) {
        wifi_scan_config_t sc = {.show_hidden = false};
        if (esp_wifi_scan_start(&sc, false) == ESP_OK) { s_scanning = true; s_scan_ms = ms_now(); }
    }
    LOCK();
    int n = s_nscan;
    if (o) {
        if (n > max) n = max;
        memcpy(o, s_scan, sizeof *o * n);
    }
    UNLOCK();
    return n;
}

void svc_wifi_connect(const char *ssid, const char *pw) {
    settings_t *s = svc_settings();
    strlcpy(s->wifi_ssid, ssid, sizeof s->wifi_ssid);
    svc_settings_save();
    char p[65];
    strlcpy(p, pw ? pw : "", sizeof p);
    nvs_str("wifi_pw", p, sizeof p, true);
    wifi_config_t wc = {0};
    strlcpy((char *)wc.sta.ssid, ssid, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, p, sizeof wc.sta.password);
    bool busy = s_up || s_wstate == WIFI_CONNECTING;
    s_wstate = WIFI_CONNECTING;
    s_fails = busy ? -1 : 0;   // the disconnect below reports once more
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    if (busy) esp_wifi_disconnect();   // the disconnect event plans the new attempt
    else esp_wifi_connect();
}

int svc_wifi_state(void) { return s_wstate; }
void svc_hotspot(bool on) { hotspot(on, false); }

static void wifi_start(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    esp_event_loop_create_default();
    s_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();   // 192.168.4.1
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_wifi_set_storage(WIFI_STORAGE_RAM);   // our own copy lives in NVS ("homedeck")
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL);
    // hotspot name from the MAC, password made once and kept
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ap_ssid, sizeof s_ap_ssid, "HomeDeck-%02X%02X", mac[4], mac[5]);
    nvs_str("ap_pass", s_ap_pass, sizeof s_ap_pass, false);
    if (strlen(s_ap_pass) < 8) {
        snprintf(s_ap_pass, sizeof s_ap_pass, "%08lu", (unsigned long)(esp_random() % 100000000UL));
        nvs_str("ap_pass", s_ap_pass, sizeof s_ap_pass, true);
    }
    wifi_config_t wc = {0};
    char pw[65];
    nvs_str("wifi_pw", pw, sizeof pw, false);
    if (!pw[0]) strlcpy(pw, CONFIG_HOMEDECK_WIFI_PASSWORD, sizeof pw);
    strlcpy((char *)wc.sta.ssid, svc_settings()->wifi_ssid, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, pw, sizeof wc.sta.password);
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(2, ESP_SNTP_SERVER_LIST("pool.ntp.org", "time.google.com"));
    esp_netif_sntp_init(&sc);
}

// ---------- HTTP ----------

static esp_err_t on_http(esp_http_client_event_t *e) {
    body_t *b = e->user_data;
    if (e->event_id == HTTP_EVENT_ON_DATA && b) {
        int n = e->data_len;
        if (b->len + n + 1 > b->cap) n = b->cap - b->len - 1;
        if (n > 0) {
            memcpy(b->buf + b->len, e->data, n);
            b->len += n;
            b->buf[b->len] = 0;
        }
    }
    return ESP_OK;
}

// One request. method NULL = GET (or POST when body is set); ctype NULL = JSON. Returns the HTTP status
// (-1 = no answer); the body lands in out->buf (PSRAM, caller frees, always allocated).
int net_http(const char *method, const char *url, const char *bearer, const char *ctype, const char *body,
             body_t *out, int cap) {
    out->buf = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
    out->len = 0;
    out->cap = cap;
    if (!out->buf) return -1;
    out->buf[0] = 0;
    esp_http_client_config_t c = {
        .url = url, .event_handler = on_http, .user_data = out, .timeout_ms = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach, .buffer_size = 4096, .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (bearer) {
        char auth[400];
        snprintf(auth, sizeof auth, "Bearer %s", bearer);
        esp_http_client_set_header(h, "Authorization", auth);
    }
    if (method) {
        esp_http_client_set_method(h, !strcmp(method, "POST") ? HTTP_METHOD_POST
                                      : !strcmp(method, "DELETE") ? HTTP_METHOD_DELETE : HTTP_METHOD_GET);
    } else if (body) {
        esp_http_client_set_method(h, HTTP_METHOD_POST);
    }
    if (body) {
        esp_http_client_set_header(h, "Content-Type", ctype ? ctype : "application/json");
        esp_http_client_set_post_field(h, body, strlen(body));
    }
    int status = esp_http_client_perform(h) == ESP_OK ? esp_http_client_get_status_code(h) : -1;
    esp_http_client_cleanup(h);
    return status;
}

static int http(const char *url, const char *token, const char *post, body_t *out, int cap) {
    return net_http(NULL, url, token, NULL, post, out, cap);
}

// Save a URL to a file (photos). Returns the HTTP status; the file is removed when it is not 200.
int net_download(const char *url, const char *bearer, const char *path) {
    esp_http_client_config_t c = {.url = url, .timeout_ms = 20000, .crt_bundle_attach = esp_crt_bundle_attach,
                                  .buffer_size = 4096};
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (bearer) {
        char auth[400];
        snprintf(auth, sizeof auth, "Bearer %s", bearer);
        esp_http_client_set_header(h, "Authorization", auth);
    }
    int status = -1;
    if (esp_http_client_open(h, 0) == ESP_OK) {
        esp_http_client_fetch_headers(h);
        status = esp_http_client_get_status_code(h);
        FILE *f = status == 200 ? fopen(path, "wb") : NULL;
        char *buf = f ? heap_caps_malloc(8192, MALLOC_CAP_SPIRAM) : NULL;
        int n;
        while (buf && (n = esp_http_client_read(h, buf, 8192)) > 0) fwrite(buf, 1, n, f);
        free(buf);
        if (f) fclose(f);
        if (status != 200) remove(path);
    }
    esp_http_client_cleanup(h);
    return status;
}

// ---------- weather ----------
static int hm_of(const char *iso) {  // "2026-12-12T07:09" -> 429
    const char *t = strchr(iso, 'T');
    return t ? atoi(t + 1) * 60 + atoi(t + 4) : -1;
}

static void fetch_weather(void) {
    const settings_t *s = svc_settings();
    char url[512];
    snprintf(url, sizeof url,
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&timezone=auto&forecast_days=7"
             "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,uv_index"
             "&hourly=temperature_2m,precipitation_probability,weather_code"
             "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset",
             s->lat, s->lon);
    body_t b;
    int st = http(url, NULL, NULL, &b, 64 * 1024);
    cJSON *j = st == 200 ? cJSON_Parse(b.buf) : NULL;
    free(b.buf);
    if (!j) {
        ESP_LOGW(TAG, "weather: HTTP %d", st);
        return;
    }
    weather_t w = {0};
    cJSON *cur = cJSON_GetObjectItem(j, "current"), *hr = cJSON_GetObjectItem(j, "hourly"), *dy = cJSON_GetObjectItem(j, "daily");
#define NUM(o, k) (cJSON_GetObjectItem(o, k) ? cJSON_GetObjectItem(o, k)->valuedouble : 0)
    w.temp = NUM(cur, "temperature_2m");
    w.feels = NUM(cur, "apparent_temperature");
    w.humidity = (int)NUM(cur, "relative_humidity_2m");
    w.code = (int)NUM(cur, "weather_code");
    w.wind_kmh = NUM(cur, "wind_speed_10m");
    w.uv = NUM(cur, "uv_index");
    dt_t now = now_local();
    cJSON *ht = cJSON_GetObjectItem(hr, "temperature_2m"), *hp = cJSON_GetObjectItem(hr, "precipitation_probability"),
          *hc = cJSON_GetObjectItem(hr, "weather_code");
    for (int i = 0; i < 24; i++) {
        int k = now.h + i;  // the hourly list starts at local midnight today
        w.hourly_temp[i] = cJSON_GetArrayItem(ht, k) ? cJSON_GetArrayItem(ht, k)->valuedouble : 0;
        w.hourly_rain[i] = cJSON_GetArrayItem(hp, k) ? cJSON_GetArrayItem(hp, k)->valueint : 0;
        w.hourly_code[i] = cJSON_GetArrayItem(hc, k) ? cJSON_GetArrayItem(hc, k)->valueint : 0;
    }
    for (int i = 0; i < 7; i++) {
        cJSON *x;
        if ((x = cJSON_GetArrayItem(cJSON_GetObjectItem(dy, "weather_code"), i))) w.day_code[i] = x->valueint;
        if ((x = cJSON_GetArrayItem(cJSON_GetObjectItem(dy, "temperature_2m_max"), i))) w.day_hi[i] = x->valuedouble;
        if ((x = cJSON_GetArrayItem(cJSON_GetObjectItem(dy, "temperature_2m_min"), i))) w.day_lo[i] = x->valuedouble;
        if ((x = cJSON_GetArrayItem(cJSON_GetObjectItem(dy, "precipitation_probability_max"), i))) w.day_rain[i] = x->valueint;
    }
    cJSON *sr = cJSON_GetArrayItem(cJSON_GetObjectItem(dy, "sunrise"), 0), *ss = cJSON_GetArrayItem(cJSON_GetObjectItem(dy, "sunset"), 0);
    w.sunrise_min = sr && sr->valuestring ? hm_of(sr->valuestring) : 420;
    w.sunset_min = ss && ss->valuestring ? hm_of(ss->valuestring) : 1140;
    w.updated = svc_now();
    w.valid = true;
    cJSON_Delete(j);
    LOCK();
    s_wx = w;
    UNLOCK();
    ESP_LOGI(TAG, "weather %.1f C code %d", w.temp, w.code);
}

// ---------- air quality (Open-Meteo, no key) ----------
static void fetch_air(void) {
    const settings_t *s = svc_settings();
    char url[400];
    snprintf(url, sizeof url,
             "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.4f&longitude=%.4f&timezone=auto"
             "&forecast_days=4&current=us_aqi,pm2_5,pm10,ozone,nitrogen_dioxide&hourly=us_aqi,pm2_5",
             s->lat, s->lon);
    body_t b;
    int st = http(url, NULL, NULL, &b, 48 * 1024);
    cJSON *j = st == 200 ? cJSON_Parse(b.buf) : NULL;
    free(b.buf);
    if (!j) {
        ESP_LOGW(TAG, "air: HTTP %d", st);
        return;
    }
    air_t a = {0};
    cJSON *cur = cJSON_GetObjectItem(j, "current"), *hr = cJSON_GetObjectItem(j, "hourly");
    a.aqi = (int)NUM(cur, "us_aqi");
    a.pm25 = NUM(cur, "pm2_5");
    a.pm10 = NUM(cur, "pm10");
    a.o3 = NUM(cur, "ozone");
    a.no2 = NUM(cur, "nitrogen_dioxide");
    cJSON *ha = cJSON_GetObjectItem(hr, "us_aqi"), *hp = cJSON_GetObjectItem(hr, "pm2_5"), *x;
    dt_t now = now_local();
    for (int i = 0; i < 24; i++) {   // the hourly list starts at local midnight today
        if ((x = cJSON_GetArrayItem(ha, now.h + i)) && cJSON_IsNumber(x)) a.hourly_aqi[i] = x->valueint;
        if ((x = cJSON_GetArrayItem(hp, now.h + i)) && cJSON_IsNumber(x)) a.hourly_pm25[i] = x->valuedouble;
    }
    for (int d = 0; d < 4; d++)
        for (int h = 0; h < 24; h++)
            if ((x = cJSON_GetArrayItem(ha, d * 24 + h)) && cJSON_IsNumber(x) && x->valueint > a.day_max_aqi[d])
                a.day_max_aqi[d] = x->valueint;
    cJSON_Delete(j);
    a.valid = cur != NULL;
    a.updated = svc_now();
    int al = s->aq_alert, before = s_air.valid ? s_air.aqi : 0;
    LOCK();
    s_air = a;
    UNLOCK();
    if (al && a.valid && before < al && a.aqi >= al) sound_play(2);   // the haze just crossed the alert level
    ESP_LOGI(TAG, "air: US AQI %d, PM2.5 %.0f", a.aqi, a.pm25);
}

void net_copy_air(air_t *o) { LOCK(); *o = s_air; UNLOCK(); }

// ---------- public holidays after the built-in years (Google's public holiday calendars, no key) ----------
// Only years the firmware does not carry are kept; two buffers, so the screen never reads a half list.
#define MAX_HX 160
static holiday_t *s_hx[2];
static int s_nhx[2], s_hx_cur, s_hx_country = -1;

int svc_holidays_extra(const struct holiday **out) {
    *out = s_hx[s_hx_cur];
    return s_hx[s_hx_cur] ? s_nhx[s_hx_cur] : 0;
}

static bool ics_field(const char *ev, const char *key, char *out, int n) {   // "\nKEY...:value" -> value
    const char *p = strstr(ev, key), *v = p ? strchr(p + 1, ':') : NULL;
    if (!v) return false;
    int k = 0;
    for (v++; *v && *v != '\n' && k < n - 1; v++) out[k++] = *v;
    out[k] = 0;
    return true;
}

static void unescape(char *s) {   // ICS "\," "\;" "\n"
    char *o = s;
    for (; *s; s++) {
        if (*s == '\\' && s[1]) { s++; *o++ = *s == 'n' ? ' ' : *s; }
        else if (*s != '\r') *o++ = *s;
    }
    *o = 0;
}

static void cut_mark(char *s, const char *mark) {
    char *p = strstr(s, mark);
    if (!p) return;
    memmove(p, p + strlen(mark), strlen(p + strlen(mark)) + 1);
    for (int n = strlen(s); n && s[n - 1] == ' '; n--) s[n - 1] = 0;
}

static uint32_t google_states(const char *desc) {
    static const char *ALIAS[][2] = {{"Malacca", "Melaka"}, {"Penang", "Pulau Pinang"}, {"Kuala Lumpur", "WP Kuala Lumpur"},
                                     {"Labuan", "WP Labuan"}, {"Putrajaya", "WP Putrajaya"}};
    const char *p = strstr(desc, "Public holiday in");
    if (!p) return 0;
    uint32_t m = 0;
    for (int i = 0; i < 16; i++) if (strstr(p, MY_STATE[i])) m |= 1u << i;
    for (int i = 0; i < 5; i++)
        if (strstr(p, ALIAS[i][0]))
            for (int k = 0; k < 16; k++) if (!strcmp(MY_STATE[k], ALIAS[i][1])) m |= 1u << k;
    return m;
}

static bool fetch_holidays(int country) {
    static const char *CAL[2] = {"en.malaysia", "id.indonesian"};
    char url[200];
    snprintf(url, sizeof url, "https://calendar.google.com/calendar/ical/%s%%23holiday%%40group.v.calendar.google.com/public/basic.ics",
             CAL[country]);
    body_t b;
    int st = http(url, NULL, NULL, &b, 768 * 1024);
    if (st != 200) { ESP_LOGW(TAG, "holidays: HTTP %d", st); free(b.buf); return false; }
    char *w = b.buf;   // unfold lines
    for (char *r = b.buf; *r; r++) {
        if (r[0] == '\r' && r[1] == '\n' && (r[2] == ' ' || r[2] == '\t')) { r += 2; continue; }
        if (r[0] == '\n' && (r[1] == ' ' || r[1] == '\t')) { r += 1; continue; }
        if (*r != '\r') *w++ = *r;
    }
    *w = 0;
    int nb = !s_hx_cur, n = 0;
    if (!s_hx[nb]) s_hx[nb] = heap_caps_calloc(MAX_HX, sizeof(holiday_t), MALLOC_CAP_SPIRAM);
    holiday_t *o = s_hx[nb];
    if (!o) { free(b.buf); return false; }
    for (char *ev = strstr(b.buf, "BEGIN:VEVENT"); ev && n < MAX_HX;) {
        char *next = strstr(ev + 12, "BEGIN:VEVENT");
        if (next) next[-1] = 0;
        char *ds = strstr(ev, "DTSTART;VALUE=DATE:");
        char desc[200] = "", name[64] = "";
        if (ics_field(ev, "\nDESCRIPTION", desc, sizeof desc)) unescape(desc);
        if (ics_field(ev, "\nSUMMARY", name, sizeof name)) unescape(name);
        int y = 0, m = 0, d = 0;
        if (ds) sscanf(ds + 19, "%4d%2d%2d", &y, &m, &d);
        ev = next;
        if (!y || !name[0] || !strncmp(desc, "Observance", 10) || !strncmp(desc, "Perayaan", 8)) continue;
        if (y <= HOLIDAY_LAST_YEAR[country]) continue;   // the built-in table is better (state holidays)
        holiday_t *h = &o[n];
        memset(h, 0, sizeof *h);
        h->y = y; h->m = m; h->d = d; h->country = country;
        if (strstr(name, "(tentative)") || strstr(name, "(belum pasti)")) h->flags |= HOL_TENTATIVE;
        cut_mark(name, "(tentative)");
        cut_mark(name, "(belum pasti)");
        cut_mark(name, "(regional holiday)");
        if (country == COUNTRY_ID && !strncmp(name, "Joint Holiday for ", 18))
            snprintf(h->name, sizeof h->name, "Cuti Bersama %s", name + 18);
        else strlcpy(h->name, name, sizeof h->name);
        if (strstr(h->name, "Cuti Bersama") || strstr(h->name, "Joint Holiday")) h->flags |= HOL_JOINT;
        if (country == COUNTRY_MY) h->states = google_states(desc);
        n++;
    }
    free(b.buf);
    s_nhx[nb] = n;
    s_hx_cur = nb;
    s_hx_country = country;
    ESP_LOGI(TAG, "holidays: %d after the built-in years", n);
    return true;
}

// ---------- Home Assistant ----------
static int kind_of(const char *id) {
    if (!strncmp(id, "light.", 6)) return DEV_LIGHT;
    if (!strncmp(id, "fan.", 4)) return DEV_FAN;
    if (!strncmp(id, "climate.", 8)) return DEV_AC;
    if (!strncmp(id, "lock.", 5)) return DEV_LOCK;
    if (!strncmp(id, "cover.", 6)) return DEV_BLIND;
    if (!strncmp(id, "scene.", 6)) return DEV_SCENE;
    if (!strncmp(id, "sensor.", 7)) return DEV_SENSOR;
    return DEV_PLUG;
}

static char s_ha_url[96], s_ha_tok[200];
static bool s_ha_loaded;

static void ha_add(const char *id, const char *name, const char *room) {   // with the lock held
    if (s_nhd >= MAX_HD) return;
    hdev_t *d = &s_hd[s_nhd++];
    memset(d, 0, sizeof *d);
    strlcpy(d->id, id, sizeof d->id);
    strlcpy(d->name, name && name[0] ? name : id, sizeof d->name);
    strlcpy(d->room, room ? room : "", sizeof d->room);
    d->kind = kind_of(d->id);
}

// Entities: the menuconfig list (id=Name=Room;...) or, when it is empty, the first useful ones Home
// Assistant reports (lights, switches, fans, climate, covers, locks, scenes).
static void ha_reload(void) {
    const settings_t *s = svc_settings();
    if (s_ha_loaded && !strcmp(s_ha_url, s->ha_url) && !strcmp(s_ha_tok, s->ha_token)) return;
    strlcpy(s_ha_url, s->ha_url, sizeof s_ha_url);
    strlcpy(s_ha_tok, s->ha_token, sizeof s_ha_tok);
    for (int n = strlen(s_ha_url); n && s_ha_url[n - 1] == '/'; n--) s_ha_url[n - 1] = 0;
    s_ha_loaded = true;
    LOCK();
    s_nhd = 0;
    UNLOCK();
    if (!s_ha_url[0]) return;
    if (CONFIG_HOMEDECK_HA_ENTITIES[0]) {
        char cfg[] = CONFIG_HOMEDECK_HA_ENTITIES;
        char *save = NULL;
        LOCK();
        for (char *it = strtok_r(cfg, ";", &save); it; it = strtok_r(NULL, ";", &save)) {
            char *name = strchr(it, '='), *room = name ? strchr(name + 1, '=') : NULL;
            if (name) *name++ = 0;
            if (room) *room++ = 0;
            ha_add(it, name, room);
        }
        UNLOCK();
        return;
    }
    char url[160];
    snprintf(url, sizeof url, "%s/api/states", s_ha_url);
    body_t b;
    int st = http(url, s_ha_tok, NULL, &b, 1024 * 1024);
    cJSON *j = st == 200 ? cJSON_Parse(b.buf) : NULL;
    free(b.buf);
    if (!j) { ESP_LOGW(TAG, "HA states: HTTP %d", st); s_ha_loaded = false; return; }
    static const char *DOM[] = {"light.", "switch.", "fan.", "climate.", "cover.", "lock.", "scene."};
    LOCK();
    for (int d = 0; d < 7; d++) {
        cJSON *e;
        cJSON_ArrayForEach(e, j) {
            const char *id = cJSON_GetStringValue(cJSON_GetObjectItem(e, "entity_id"));
            const char *state = cJSON_GetStringValue(cJSON_GetObjectItem(e, "state"));
            if (!id || strncmp(id, DOM[d], strlen(DOM[d])) || (state && !strcmp(state, "unavailable"))) continue;
            ha_add(id, cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(e, "attributes"), "friendly_name")), "");
        }
    }
    UNLOCK();
    cJSON_Delete(j);
    ESP_LOGI(TAG, "HA: %d entities", s_nhd);
}

static void ha_poll(void) {
    if (!s_ha_url[0]) return;
    for (int i = 0; i < s_nhd; i++) {
        char url[200];
        snprintf(url, sizeof url, "%s/api/states/%s", s_ha_url, s_hd[i].id);
        body_t b;
        int st = http(url, s_ha_tok, NULL, &b, 8192);
        cJSON *j = st == 200 ? cJSON_Parse(b.buf) : NULL;
        free(b.buf);
        if (!j) continue;
        const char *state = cJSON_GetStringValue(cJSON_GetObjectItem(j, "state"));
        cJSON *at = cJSON_GetObjectItem(j, "attributes");
        LOCK();
        hdev_t *d = &s_hd[i];
        if (state) {
            d->on = !strcmp(state, "on") || !strcmp(state, "locked") || !strcmp(state, "open") ||
                    (d->kind == DEV_AC && strcmp(state, "off"));
            if (d->kind == DEV_SENSOR) { d->value = (int)(atof(state) * 10); d->on = true; }
        }
        cJSON *x;
        if (d->kind == DEV_LIGHT && (x = cJSON_GetObjectItem(at, "brightness")) && cJSON_IsNumber(x)) d->value = x->valueint * 100 / 255;
        if (d->kind == DEV_AC && (x = cJSON_GetObjectItem(at, "temperature")) && cJSON_IsNumber(x)) d->value = x->valueint;
        if (d->kind == DEV_FAN && (x = cJSON_GetObjectItem(at, "percentage")) && cJSON_IsNumber(x)) d->value = x->valueint;
        if (d->kind == DEV_BLIND && (x = cJSON_GetObjectItem(at, "current_position")) && cJSON_IsNumber(x)) d->value = x->valueint;
        UNLOCK();
        cJSON_Delete(j);
    }
}

static void ha_send(const cmd_t *c) {
    if (!s_ha_url[0]) return;
    int kind = kind_of(c->id);
    char domain[16], svc[24], body[160];
    strlcpy(domain, c->id, sizeof domain);
    char *dot = strchr(domain, '.');
    if (dot) *dot = 0;
    snprintf(body, sizeof body, "{\"entity_id\":\"%s\"}", c->id);
    bool on = false;
    LOCK();
    for (int i = 0; i < s_nhd; i++)
        if (!strcmp(s_hd[i].id, c->id)) on = s_hd[i].on;
    UNLOCK();
    if (!strcmp(c->action, "set") && kind == DEV_AC) {
        strcpy(svc, "set_temperature");
        snprintf(body, sizeof body, "{\"entity_id\":\"%s\",\"temperature\":%d}", c->id, c->value);
    } else if (kind == DEV_LOCK) strcpy(svc, on ? "unlock" : "lock");
    else if (kind == DEV_SCENE) strcpy(svc, "turn_on");
    else if (kind == DEV_AC) strcpy(svc, on ? "turn_off" : "turn_on");
    else strcpy(svc, "toggle");
    char url[200];
    snprintf(url, sizeof url, "%s/api/services/%s/%s", s_ha_url, domain, svc);
    body_t b;
    int st = http(url, s_ha_tok, body, &b, 4096);
    free(b.buf);
    ESP_LOGI(TAG, "HA %s %s -> %d", domain, svc, st);
}

void net_home_command(const char *id, const char *action, int value) {
    LOCK();
    for (int i = 0; i < s_nhd; i++)  // show the change at once; the next poll confirms it
        if (!strcmp(s_hd[i].id, id)) {
            if (!strcmp(action, "toggle") && s_hd[i].kind != DEV_SCENE) s_hd[i].on = !s_hd[i].on;
            if (!strcmp(action, "set")) s_hd[i].value = value;
        }
    if (s_ncmd < 8) {
        cmd_t *c = &s_cmd[s_ncmd++];
        strlcpy(c->id, id, sizeof c->id);
        strlcpy(c->action, action, sizeof c->action);
        c->value = value;
    }
    UNLOCK();
}

// ---------- network watch: TCP connect with a 2 s timeout ----------
#define MAX_W 6
static watch_t s_w[MAX_W];
static int s_nw;

static char s_watch_cfg[200];
static bool s_watch_loaded;

static void watch_reload(void) {   // settings.watch: Name=host:port;...
    const settings_t *st = svc_settings();
    if (s_watch_loaded && !strcmp(s_watch_cfg, st->watch)) return;
    s_watch_loaded = true;
    strlcpy(s_watch_cfg, st->watch, sizeof s_watch_cfg);
    char cfg[sizeof s_watch_cfg];
    strlcpy(cfg, s_watch_cfg, sizeof cfg);
    char *save = NULL;
    LOCK();
    s_nw = 0;
    for (char *it = strtok_r(cfg, ";", &save); it && s_nw < MAX_W; it = strtok_r(NULL, ";", &save)) {
        watch_t *w = &s_w[s_nw];
        if (!watch_parse(it, w)) continue;
        s_nw++;
        for (int k = 0; k < 30; k++) w->hist[k] = -2;  // -2 = not checked yet (drawn as failed until then)
        w->ms = -1;
    }
    UNLOCK();
}

static int tcp_ms(const char *host, int port) {
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *ai = NULL;
    char ps[8];
    snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host, ps, &hints, &ai) || !ai) return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0), ms = -1;
    if (fd >= 0) {
        fcntl(fd, F_SETFL, O_NONBLOCK);
        int64_t t0 = esp_timer_get_time();
        int r = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (r == 0 || errno == EINPROGRESS) {
            fd_set wf;
            FD_ZERO(&wf);
            FD_SET(fd, &wf);
            struct timeval tv = {2, 0};
            int err = 0;
            socklen_t el = sizeof err;
            if (select(fd + 1, NULL, &wf, NULL, &tv) == 1 && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) && !err)
                ms = (int)((esp_timer_get_time() - t0) / 1000);
        }
        close(fd);
    }
    freeaddrinfo(ai);
    return ms;
}

// HTTP check (SAP /sap/public/ping): up when the page answers 2xx/3xx within 3 s. Plain http only.
static int http_ms(const char *host, int port, const char *path, int *code) {
    char url[128];
    snprintf(url, sizeof url, "http://%s:%d%s", host, port, path);
    esp_http_client_config_t c = {.url = url, .timeout_ms = 3000, .disable_auto_redirect = true};
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (!h) return -1;
    int64_t t0 = esp_timer_get_time();
    *code = esp_http_client_perform(h) == ESP_OK ? esp_http_client_get_status_code(h) : 0;
    int ms = (int)((esp_timer_get_time() - t0) / 1000);
    esp_http_client_cleanup(h);
    return *code >= 200 && *code < 400 ? ms : -1;
}

static void watch_check(void) {
    for (int i = 0; i < s_nw; i++) {
        char host[sizeof s_w[i].host], path[sizeof s_w[i].path];
        strlcpy(host, s_w[i].host, sizeof host);
        strlcpy(path, s_w[i].path, sizeof path);
        int code = 0;
        int ms = path[0] ? http_ms(host, s_w[i].port, path, &code) : tcp_ms(host, s_w[i].port);
        LOCK();
        watch_t *w = &s_w[i];
        w->code = code;
        memmove(w->hist, w->hist + 1, sizeof(int) * 29);
        w->hist[29] = ms;
        bool up = ms >= 0;
        if (up != w->up || !w->since) w->since = svc_now();
        w->up = up;
        w->ms = ms;
        UNLOCK();
    }
}

int net_copy_watch(watch_t *o, int max) {
    LOCK();
    int n = s_nw < max ? s_nw : max;
    memcpy(o, s_w, sizeof(watch_t) * n);
    UNLOCK();
    return n;
}

// ---------- tennis today: ESPN's public scoreboard (ATP + WTA) ----------
#define MAX_TM 48
static tmatch_t s_tm[MAX_TM];
static int s_ntm;
static int64_t s_tm_upd;
static bool s_tm_live;

static int64_t iso_utc(const char *s) {   // "2026-12-12T19:30Z"
    int y, mo, d, h = 0, mi = 0;
    if (!s || sscanf(s, "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) < 3) return 0;
    return days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60;
}

static void player_name(cJSON *c, char *out, int n) {
    out[0] = 0;
    cJSON *a = cJSON_GetObjectItem(c, "athlete");
    const char *nm = cJSON_GetStringValue(cJSON_GetObjectItem(a, "displayName"));
    if (nm) { strlcpy(out, nm, n); return; }
    cJSON *ro = cJSON_GetObjectItem(cJSON_GetObjectItem(c, "roster"), "athletes");   // doubles
    if (!ro) ro = cJSON_GetObjectItem(c, "athletes");
    cJSON *x;
    cJSON_ArrayForEach(x, ro) {
        const char *sn = cJSON_GetStringValue(cJSON_GetObjectItem(x, "shortName"));
        if (!sn) sn = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(x, "athlete"), "shortName"));
        if (!sn) continue;
        if (out[0]) strlcat(out, " / ", n);
        strlcat(out, sn, n);
    }
    if (!out[0] && (nm = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(c, "team"), "displayName"))))
        strlcpy(out, nm, n);
    if (!out[0]) strlcpy(out, "TBD", n);
}

static int tennis_parse(const char *tour, const char *json, tmatch_t *out, int n, int max) {
    cJSON *j = cJSON_Parse(json);
    if (!j) return n;
    int64_t now = svc_now();
    cJSON *ev;
    cJSON_ArrayForEach(ev, cJSON_GetObjectItem(j, "events")) {
        const char *evname = cJSON_GetStringValue(cJSON_GetObjectItem(ev, "shortName"));
        if (!evname) evname = cJSON_GetStringValue(cJSON_GetObjectItem(ev, "name"));
        cJSON *g;
        cJSON_ArrayForEach(g, cJSON_GetObjectItem(ev, "groupings")) {
            cJSON *c;
            cJSON_ArrayForEach(c, cJSON_GetObjectItem(g, "competitions")) {
                if (n >= max) break;
                const char *state = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(cJSON_GetObjectItem(c, "status"), "type"), "state"));
                int64_t start = iso_utc(cJSON_GetStringValue(cJSON_GetObjectItem(c, "date")));
                bool live = state && !strcmp(state, "in");
                // today = live, or starting from 14 h ago to 24 h ahead (the tours play in every time zone)
                if (!live && (start < now - 14 * 3600 || start > now + 24 * 3600)) continue;
                tmatch_t *m = &out[n];
                memset(m, 0, sizeof *m);
                strlcpy(m->tour, tour, sizeof m->tour);
                strlcpy(m->event, evname ? evname : "", sizeof m->event);
                const char *rd = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(c, "round"), "displayName"));
                const char *ty = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(c, "type"), "text"));
                snprintf(m->round, sizeof m->round, "%s%s%s", ty && strstr(ty, "Doubles") ? "Doubles " : "", rd ? rd : "", "");
                const char *court = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(c, "venue"), "court"));
                strlcpy(m->court, court ? court : "", sizeof m->court);
                m->start = start;
                m->state = live ? TM_LIVE : state && !strcmp(state, "post") ? TM_FINAL : TM_SCHEDULED;
                m->winner = -1;
                for (int p = 0; p < 2; p++)
                    for (int s = 0; s < 5; s++) m->sets[p][s] = -1;
                cJSON *cp;
                int k = 0;
                cJSON_ArrayForEach(cp, cJSON_GetObjectItem(c, "competitors")) {
                    cJSON *o = cJSON_GetObjectItem(cp, "order");
                    int p = o && cJSON_IsNumber(o) ? (o->valueint == 2) : k;   // order 1 is shown first
                    if (p > 1) break;
                    player_name(cp, m->name[p], sizeof m->name[p]);
                    cJSON *rk = cJSON_GetObjectItem(cJSON_GetObjectItem(cp, "curatedRank"), "current");
                    if (rk && cJSON_IsNumber(rk) && rk->valueint > 0 && rk->valueint <= 32) m->seed[p] = rk->valueint;
                    if (cJSON_IsTrue(cJSON_GetObjectItem(cp, "winner"))) m->winner = p;
                    cJSON *ls;
                    int s = 0;
                    cJSON_ArrayForEach(ls, cJSON_GetObjectItem(cp, "linescores")) {
                        if (s >= 5) break;
                        cJSON *v = cJSON_GetObjectItem(ls, "value");
                        if (v && cJSON_IsNumber(v)) m->sets[p][s++] = (int)v->valuedouble;
                    }
                    k++;
                }
                if (m->state != TM_FINAL) m->winner = -1;
                n++;
            }
        }
    }
    cJSON_Delete(j);
    return n;
}

static void fetch_tennis(void) {
    static tmatch_t tm[MAX_TM];
    int n = 0;
    bool ok = false;
    static const char *tours[2][2] = {{"ATP", "atp"}, {"WTA", "wta"}};
    for (int t = 0; t < 2; t++) {
        char url[120];
        snprintf(url, sizeof url, "https://site.api.espn.com/apis/site/v2/sports/tennis/%s/scoreboard", tours[t][1]);
        body_t b;
        int st = http(url, NULL, NULL, &b, 2 * 1024 * 1024);   // a Grand Slam day is large
        if (st == 200) { n = tennis_parse(tours[t][0], b.buf, tm, n, MAX_TM); ok = true; }
        else ESP_LOGW(TAG, "tennis %s: HTTP %d", tours[t][0], st);
        free(b.buf);
    }
    if (!ok) return;
    bool live = false;
    for (int i = 0; i < n; i++) live |= tm[i].state == TM_LIVE;
    LOCK();
    memcpy(s_tm, tm, sizeof(tmatch_t) * n);
    s_ntm = n;
    s_tm_upd = svc_now();
    s_tm_live = live;
    UNLOCK();
    ESP_LOGI(TAG, "tennis: %d matches%s", n, live ? ", live" : "");
}

int net_copy_tennis(tmatch_t *o, int max, int64_t *updated) {
    LOCK();
    int n = s_ntm < max ? s_ntm : max;
    memcpy(o, s_tm, sizeof(tmatch_t) * n);
    *updated = s_tm_upd;
    UNLOCK();
    return n;
}

// ---------- copies for the UI ----------
void net_copy_weather(weather_t *o) { LOCK(); *o = s_wx; UNLOCK(); }
int net_copy_home(hdev_t *o, int max) {
    LOCK();
    int n = s_ha_url[0] ? (s_nhd < max ? s_nhd : max) : 0;
    memcpy(o, s_hd, sizeof(hdev_t) * n);
    UNLOCK();
    return n;
}

// ---------- the task ----------
static void net_task(void *arg) {
    int64_t next_wx = 0, next_air = 0, next_ha = 0, next_watch = 0, next_tennis = 0, next_hol = 0, next_sch = 0;
    int air_city = -1;
    schools_load_cache();   // last week's school list from the SD card (mounted by sound_init)
    for (;;) {
        cmd_t pending[8];
        int np = 0;
        LOCK();
        np = s_ncmd;
        memcpy(pending, s_cmd, sizeof(cmd_t) * np);
        s_ncmd = 0;
        UNLOCK();
        if (!s_up && s_retry_ms && ms_now() >= s_retry_ms && svc_settings()->wifi_ssid[0]) {
            s_retry_ms = 0;
            esp_wifi_connect();
        }
        watch_reload();   // settings may have changed on the screen or the phone page
        if (s_up) {
            ha_reload();
            for (int i = 0; i < np; i++) ha_send(&pending[i]);
            int64_t now = svc_now();
            const settings_t *s = svc_settings();
            int city = (int)(s->lat * 100) * 7 + (int)(s->lon * 100);   // a new city: fetch again at once
            if (city != air_city) { next_wx = next_air = 0; air_city = city; }
            if (s->country != s_hx_country) next_hol = 0;
            if (svc_time_valid()) {
                if (now >= next_wx) { fetch_weather(); next_wx = now + (s_wx.valid ? 900 : 60); }
                if (now >= next_air) { fetch_air(); next_air = now + (s_air.valid ? 1800 : 120); }
                if (now >= next_sch) next_sch = now + (schools_fetch() ? 7 * 86400 : 6 * 3600);
                if (now >= next_hol) {   // only needed once the calendar is past the built-in years
                    dt_t t = now_local();
                    bool need = t.y + 1 > HOLIDAY_LAST_YEAR[s->country];
                    if (need) next_hol = now + (fetch_holidays(s->country) ? 7 * 86400 : 3600);
                    else { s_hx_country = s->country; next_hol = now + 86400; }
                }
                // live scores once a minute while the Tennis screen is open, else every 15 min
                bool watching = ui_current() == &APP_TENNIS;
                if (now >= next_tennis) { fetch_tennis(); next_tennis = now + (watching && s_tm_live ? 60 : watching ? 300 : 900); }
            }
            if (now >= next_ha || np) { ha_poll(); next_ha = now + 15; }
            if (now >= next_watch) { watch_check(); next_watch = now + 30; }
        }
        vTaskDelay(pdMS_TO_TICKS(np ? 300 : 1000));
    }
}

void net_start(void) {
    s_mx = xSemaphoreCreateMutex();
    wifi_start();
    xTaskCreatePinnedToCore(net_task, "net", 12288, NULL, 4, NULL, 0);
}
