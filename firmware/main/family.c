// The phone page (optional): http://<display ip>/ on the home Wi-Fi, or http://192.168.4.1/ on the
// display's own hotspot. Family board items (kept in NVS), photo upload to the SD card, and the settings
// that are long to type on the screen (Wi-Fi, Home Assistant token, network watch, family names).
// No login, like a paper note on the fridge: the page can be switched off in Settings > Wi-Fi + phone.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "device.h"
#include "display.h"
#include <sys/stat.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "family";
#define MAXF 48
static fam_item_t s_it[MAXF];
static int s_n;
static SemaphoreHandle_t s_mx;
static const uint32_t COLORS[4] = {0x6EA8FE, 0xF472B6, 0xFBBF24, 0x34D399};

#define LOCK() xSemaphoreTake(s_mx, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mx)

static void save(void) {   // called with the lock held
    nvs_handle_t h;
    if (nvs_open("family", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, "items", s_it, sizeof(fam_item_t) * s_n);
    nvs_commit(h);
    nvs_close(h);
}

// ---------- svc.h ----------
// Members are the names in Settings (empty names are left out; the index stays the settings slot)
static int members(char names[4][16]) {
    const settings_t *st = svc_settings();
    for (int i = 0; i < 4; i++) strlcpy(names[i], st->family[i], 16);
    return 4;
}

int svc_family_members(char names[][16], uint32_t *colors, int max) {
    const settings_t *st = svc_settings();
    int k = 0;
    for (int i = 0; i < 4 && k < max; i++)
        if (st->family[i][0]) { strlcpy(names[k], st->family[i], 16); colors[k] = COLORS[i]; k++; }
    return k;
}

int svc_family(fam_item_t *o, int max) {
    if (!s_mx) return 0;
    LOCK();
    int n = s_n < max ? s_n : max;
    memcpy(o, s_it, sizeof *o * n);
    UNLOCK();
    return n;
}

void svc_family_toggle(int i) {
    LOCK();
    if (i >= 0 && i < s_n) { s_it[i].done = !s_it[i].done; save(); }
    UNLOCK();
}

void svc_family_add(int kind, const char *text, int who) {
    if (!text || !text[0] || kind < 0 || kind > 2) return;
    LOCK();
    if (s_n == MAXF) s_n--;   // full: the oldest item goes
    memmove(&s_it[1], &s_it[0], sizeof s_it[0] * s_n);
    s_n++;
    memset(&s_it[0], 0, sizeof s_it[0]);
    s_it[0].kind = kind;
    strlcpy(s_it[0].text, text, sizeof s_it[0].text);
    s_it[0].who = who >= 0 && who < 4 ? who : -1;
    s_it[0].when = svc_now();
    save();
    UNLOCK();
}

void svc_family_clear(int kind) {
    LOCK();
    int k = 0;
    for (int i = 0; i < s_n; i++)
        if (!(s_it[i].kind == kind && (s_it[i].done || kind == FAM_NOTE))) s_it[k++] = s_it[i];
    s_n = k;
    save();
    UNLOCK();
}

// ---------- web page ----------
static void html_esc(httpd_req_t *r, const char *s) {
    char b[8];
    for (; *s; s++) {
        const char *e = *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : *s == '&' ? "&amp;" : *s == '"' ? "&quot;" : NULL;
        if (e) httpd_resp_sendstr_chunk(r, e);
        else { b[0] = *s; b[1] = 0; httpd_resp_sendstr_chunk(r, b); }
    }
}

static const char *STYLE =
    "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>HomeDeck</title><style>body{font-family:system-ui,sans-serif;background:#0b0e13;color:#eef1f5;"
    "margin:0;padding:16px;max-width:560px}h1{font-size:22px}h2{font-size:16px;color:#fb923c;margin:22px 0 8px}"
    "nav a{margin-right:14px;color:#6ea8fe}label{display:block;margin:12px 0 4px;color:#8c96a8;font-size:14px}"
    "input,select,button{font:inherit;padding:10px;border-radius:10px;border:1px solid #2a3240;background:#161b24;"
    "color:#eef1f5;box-sizing:border-box}input.w{width:100%}button{background:#fb923c;color:#0b0e13;border:0;"
    "font-weight:600;margin-top:16px}.n{color:#8c96a8;font-size:13px}</style></head><body>"
    "<nav><a href=/>Family board</a><a href=/photos>Photos</a><a href=/settings>Settings</a></nav>";

static bool allowed(httpd_req_t *r) {
    if (svc_settings()->phone_access) return true;
    httpd_resp_set_status(r, "403 Forbidden");
    httpd_resp_set_type(r, "text/html");
    httpd_resp_sendstr(r, "<!doctype html><meta name=viewport content='width=device-width'><p style='font-family:sans-serif'>"
                          "The phone page is switched off on the display (Settings &gt; Wi-Fi + phone).</p>");
    return false;
}

static esp_err_t page(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    char mem[4][16];
    int nmem = members(mem);
    static const char *head =
        "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>Family board</title><style>body{font-family:system-ui,sans-serif;background:#0b0e13;color:#eef1f5;"
        "margin:0;padding:16px;max-width:560px}h1{font-size:22px}h2{font-size:16px;color:#fb923c;margin:22px 0 8px}"
        "form.add{display:flex;gap:6px;margin:8px 0}input,select,button{font:inherit;padding:10px;border-radius:10px;"
        "border:1px solid #2a3240;background:#161b24;color:#eef1f5}input[name=t]{flex:1}button{background:#fb923c;"
        "color:#0b0e13;border:0;font-weight:600}a{color:inherit;text-decoration:none}.it{display:block;padding:12px;"
        "margin:6px 0;border-radius:12px;background:#161b24}.done{color:#5b6476;text-decoration:line-through}"
        ".who{color:#8c96a8;font-size:13px}</style></head><body><h1>Family board</h1>";
    static const char *names[3] = {"Notes", "Chores today", "Shopping list"};
    httpd_resp_set_type(r, "text/html");
    httpd_resp_sendstr_chunk(r, head);
    httpd_resp_sendstr_chunk(r, "<p><a href=/photos style='color:#6ea8fe'>Photos</a> &nbsp; <a href=/settings style='color:#6ea8fe'>Settings</a></p>");
    static fam_item_t it[MAXF];
    int n = svc_family(it, MAXF);
    char b[160];
    for (int k = 0; k < 3; k++) {
        snprintf(b, sizeof b, "<h2>%s</h2><form class=add method=post action=/add><input type=hidden name=k value=%d>"
                 "<input name=t maxlength=60 placeholder='Write...' required><select name=w><option value=-1>Everyone</option>",
                 names[k], k);
        httpd_resp_sendstr_chunk(r, b);
        for (int m = 0; m < nmem; m++) {
            if (!mem[m][0]) continue;
            snprintf(b, sizeof b, "<option value=%d>", m);
            httpd_resp_sendstr_chunk(r, b);
            html_esc(r, mem[m]);
            httpd_resp_sendstr_chunk(r, "</option>");
        }
        httpd_resp_sendstr_chunk(r, "</select><button>Add</button></form>");
        for (int i = 0; i < n; i++) {
            if (it[i].kind != k) continue;
            snprintf(b, sizeof b, "<a class='it%s' href='/toggle?i=%d'>%s ", it[i].done ? " done" : "", i,
                     k == FAM_NOTE ? "" : it[i].done ? "&#9745;" : "&#9744;");
            httpd_resp_sendstr_chunk(r, b);
            html_esc(r, it[i].text);
            httpd_resp_sendstr_chunk(r, " <span class=who>");
            if (it[i].who >= 0 && it[i].who < nmem) html_esc(r, mem[it[i].who]);
            httpd_resp_sendstr_chunk(r, "</span></a>");
        }
    }
    httpd_resp_sendstr_chunk(r, "</body></html>");
    return httpd_resp_sendstr_chunk(r, NULL);
}

static void url_decode(char *s) {
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') *o++ = ' ';
        else if (*s == '%' && s[1] && s[2]) { char h[3] = {s[1], s[2], 0}; *o++ = (char)strtol(h, NULL, 16); s += 2; }
        else *o++ = *s;
    }
    *o = 0;
}

static esp_err_t back(httpd_req_t *r) {
    httpd_resp_set_status(r, "303 See Other");
    httpd_resp_set_hdr(r, "Location", "/");
    return httpd_resp_send(r, NULL, 0);
}

static esp_err_t add(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    char body[256] = "", v[128];
    int len = r->content_len < (int)sizeof body - 1 ? r->content_len : (int)sizeof body - 1;
    if (len > 0 && httpd_req_recv(r, body, len) == len) {
        body[len] = 0;
        int k = 0, w = -1;
        if (httpd_query_key_value(body, "k", v, sizeof v) == ESP_OK) k = atoi(v);
        if (httpd_query_key_value(body, "w", v, sizeof v) == ESP_OK) w = atoi(v);
        if (httpd_query_key_value(body, "t", v, sizeof v) == ESP_OK) {
            url_decode(v);
            svc_family_add(k, v, w);
        }
    }
    return back(r);
}

static esp_err_t toggle(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    char q[32], v[8];
    if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "i", v, sizeof v) == ESP_OK)
        svc_family_toggle(atoi(v));
    return back(r);
}

// ---------- the family's own school dates (Settings > School holidays > Own school dates) ----------
static char s_school[1024];
const char *svc_school_text(void) { return s_school; }

static void school_save(void) {
    nvs_handle_t h;
    if (nvs_open("family", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, "school", s_school);
    nvs_commit(h);
    nvs_close(h);
}

// ---------- settings that are long to type on the screen ----------
static void input(httpd_req_t *r, const char *label, const char *name, const char *value, const char *type, const char *note) {
    char b[200];
    snprintf(b, sizeof b, "<label>%s</label><input class=w type=%s name=%s maxlength=200 value=\"", label, type, name);
    httpd_resp_sendstr_chunk(r, b);
    html_esc(r, value);
    httpd_resp_sendstr_chunk(r, "\">");
    if (note) { httpd_resp_sendstr_chunk(r, "<div class=n>"); httpd_resp_sendstr_chunk(r, note); httpd_resp_sendstr_chunk(r, "</div>"); }
}

static esp_err_t settings_page(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    static settings_t st;
    st = *svc_settings();
    httpd_resp_set_type(r, "text/html");
    httpd_resp_sendstr_chunk(r, STYLE);
    httpd_resp_sendstr_chunk(r, "<h1>Settings</h1><form method=post action=/settings><h2>Home Wi-Fi</h2>");
    input(r, "Network name", "ssid", st.wifi_ssid, "text", NULL);
    input(r, "Password", "pw", "", "password", "Empty = keep the saved password.");
    httpd_resp_sendstr_chunk(r, "<h2>Home Assistant</h2>");
    input(r, "Address", "ha", st.ha_url, "url", "e.g. http://192.168.0.30:8123");
    input(r, "Long-lived access token", "tok", "", "password",
          st.ha_token[0] ? "A token is saved. Empty = keep it." : "Profile &gt; Security &gt; Long-lived access tokens.");
    httpd_resp_sendstr_chunk(r, "<h2>Voice</h2>");
    input(r, "Google Speech-to-Text API key", "gkey", "", "password",
          st.google_key[0] ? "A key is saved. Empty = keep it; one space = remove it."
                           : "Only for Voice &gt; Offline + Google or Google only. Google Cloud console: enable the "
                             "Cloud Speech-to-Text API, Credentials &gt; Create API key, restrict it to that API.");
    httpd_resp_sendstr_chunk(r, "<h2>Network watch</h2>");
    input(r, "Hosts", "watch", st.watch, "text", "Name=host:port; Name=https://host; Name=http://host:port/path (up to 6)");
    httpd_resp_sendstr_chunk(r, "<h2>Family board</h2>");
    for (int i = 0; i < 4; i++) {
        char n[8], l[16];
        snprintf(n, sizeof n, "f%d", i);
        snprintf(l, sizeof l, "Member %d", i + 1);
        input(r, l, n, st.family[i], "text", NULL);
    }
    httpd_resp_sendstr_chunk(r, "<h2>School dates</h2><label>One holiday per line: first day, last day, name. "
                                "Shown when Settings &gt; Family + alerts &gt; School holidays is \"Own school dates\".</label>"
                                "<textarea name=school rows=10 style='width:100%;font:inherit;background:#161b24;color:#eef1f5;"
                                "border:1px solid #2a3240;border-radius:10px;padding:10px;box-sizing:border-box' "
                                "placeholder='2027-03-20 2027-04-04 Easter holidays&#10;2027-02-05 Chinese New Year Eve'>");
    html_esc(r, s_school);
    httpd_resp_sendstr_chunk(r, "</textarea><button>Save</button></form></body></html>");
    return httpd_resp_sendstr_chunk(r, NULL);
}

static esp_err_t settings_post(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    static char body[4200];
    int len = r->content_len < (int)sizeof body - 1 ? r->content_len : (int)sizeof body - 1, got = 0;
    while (got < len) {
        int k = httpd_req_recv(r, body + got, len - got);
        if (k <= 0) return back(r);
        got += k;
    }
    body[got] = 0;
    static char v[256];
    char ssid[33] = "", pw[65] = "";
    bool wifi = false;
    if (display_lock(-1)) {   // the screen reads the same settings
        settings_t *st = svc_settings();
        if (httpd_query_key_value(body, "ssid", v, sizeof v) == ESP_OK) {
            url_decode(v);
            strlcpy(ssid, v, sizeof ssid);
            wifi = strcmp(ssid, st->wifi_ssid) != 0;
        }
        if (httpd_query_key_value(body, "pw", v, sizeof v) == ESP_OK && v[0]) { url_decode(v); strlcpy(pw, v, sizeof pw); wifi = true; }
        if (httpd_query_key_value(body, "ha", v, sizeof v) == ESP_OK) { url_decode(v); strlcpy(st->ha_url, v, sizeof st->ha_url); }
        if (httpd_query_key_value(body, "tok", v, sizeof v) == ESP_OK && v[0]) { url_decode(v); strlcpy(st->ha_token, v, sizeof st->ha_token); }
        if (httpd_query_key_value(body, "gkey", v, sizeof v) == ESP_OK && v[0]) {   // "+" = a space: remove the key
            url_decode(v);
            strlcpy(st->google_key, strcmp(v, " ") ? v : "", sizeof st->google_key);
        }
        if (httpd_query_key_value(body, "watch", v, sizeof v) == ESP_OK) { url_decode(v); strlcpy(st->watch, v, sizeof st->watch); }
        for (int i = 0; i < 4; i++) {
            char n[4] = {'f', (char)('0' + i), 0};
            if (httpd_query_key_value(body, n, v, sizeof v) == ESP_OK) { url_decode(v); strlcpy(st->family[i], v, sizeof st->family[i]); }
        }
        static char sch[3200];   // still url-encoded here
        if (httpd_query_key_value(body, "school", sch, sizeof sch) == ESP_OK) {   // keeps the text the UI parses
            url_decode(sch);
            strlcpy(s_school, sch, sizeof s_school);
            school_save();
        }
        svc_settings_save();
        display_unlock();
    }
    if (wifi && ssid[0]) svc_wifi_connect(ssid, pw);   // a new network without a password = an open one
    ESP_LOGI(TAG, "settings saved from a phone");
    httpd_resp_set_status(r, "303 See Other");
    httpd_resp_set_hdr(r, "Location", "/settings");
    return httpd_resp_send(r, NULL, 0);
}

// ---------- photos from the phone, straight onto the SD card ----------
static esp_err_t photos_page(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    httpd_resp_set_type(r, "text/html");
    httpd_resp_sendstr_chunk(r, STYLE);
    httpd_resp_sendstr_chunk(r,
        "<h1>Photos</h1><p class=n>JPEG pictures go to the display's SD card (folder photos). Large pictures are fine; "
        "the display scales them.</p><input id=f type=file accept=image/jpeg multiple><p id=s></p><script>"
        "f.onchange=async()=>{let ok=0;for(const x of f.files){s.textContent='Sending '+x.name+'...';"
        "const r=await fetch('/photo?n='+encodeURIComponent(x.name),{method:'POST',body:x});if(r.ok)ok++;}"
        "s.textContent=ok+' of '+f.files.length+' saved.';};</script></body></html>");
    return httpd_resp_sendstr_chunk(r, NULL);
}

static esp_err_t photo_post(httpd_req_t *r) {
    if (!allowed(r)) return ESP_OK;
    if (r->content_len <= 0 || r->content_len > 12 * 1024 * 1024) return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "size");
    char q[96], n[64] = "phone", path[96];
    if (httpd_req_get_url_query_str(r, q, sizeof q) == ESP_OK && httpd_query_key_value(q, "n", n, sizeof n) == ESP_OK) url_decode(n);
    for (char *c = n; *c; c++)   // a plain file name
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '.' || *c == '-')) *c = '_';
    char *dot = strrchr(n, '.');
    if (dot) *dot = 0;
    n[24] = 0;
    mkdir("/sdcard/photos", 0775);
    snprintf(path, sizeof path, "/sdcard/photos/%s_%lld.jpg", n, (long long)(svc_now() % 1000000));
    FILE *f = fopen(path, "wb");
    if (!f) return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "no SD card");
    static char buf[8192];
    int left = r->content_len;
    while (left > 0) {
        int k = httpd_req_recv(r, buf, left < (int)sizeof buf ? left : (int)sizeof buf);
        if (k == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (k <= 0) break;
        fwrite(buf, 1, k, f);
        left -= k;
    }
    fclose(f);
    if (left) { remove(path); return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "cut off"); }
    photo_rescan();
    ESP_LOGI(TAG, "photo from a phone: %s", path);
    return httpd_resp_sendstr(r, "ok");
}

void family_start(void) {
    s_mx = xSemaphoreCreateMutex();
    nvs_handle_t h;
    size_t len = sizeof s_it;
    if (nvs_open("family", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "items", s_it, &len) == ESP_OK) s_n = (int)(len / sizeof(fam_item_t));
        size_t sl = sizeof s_school;
        if (nvs_get_str(h, "school", s_school, &sl) != ESP_OK) s_school[0] = 0;
        nvs_close(h);
    }
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 8192;
    c.max_uri_handlers = 10;
    c.recv_wait_timeout = 20;   // photo uploads
    httpd_handle_t srv;
    if (httpd_start(&srv, &c) != ESP_OK) { ESP_LOGE(TAG, "web page not started"); return; }
    httpd_uri_t u1 = {.uri = "/", .method = HTTP_GET, .handler = page};
    httpd_uri_t u2 = {.uri = "/add", .method = HTTP_POST, .handler = add};
    httpd_uri_t u3 = {.uri = "/toggle", .method = HTTP_GET, .handler = toggle};
    httpd_register_uri_handler(srv, &u1);
    httpd_register_uri_handler(srv, &u2);
    httpd_register_uri_handler(srv, &u3);
    httpd_uri_t u4 = {.uri = "/settings", .method = HTTP_GET, .handler = settings_page};
    httpd_uri_t u5 = {.uri = "/settings", .method = HTTP_POST, .handler = settings_post};
    httpd_uri_t u6 = {.uri = "/photos", .method = HTTP_GET, .handler = photos_page};
    httpd_uri_t u7 = {.uri = "/photo", .method = HTTP_POST, .handler = photo_post};
    httpd_register_uri_handler(srv, &u4);
    httpd_register_uri_handler(srv, &u5);
    httpd_register_uri_handler(srv, &u6);
    httpd_register_uri_handler(srv, &u7);
    ESP_LOGI(TAG, "%d items, phone page on port 80", s_n);
}
