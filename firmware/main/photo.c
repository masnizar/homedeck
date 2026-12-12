// Photo frame on the device.
//  - Photos: JPEG files in /sdcard/photos (own pictures) and /sdcard/photos/google (downloaded copies).
//  - Decoding: espressif/esp_jpeg (TJpgDec) into PSRAM as RGB565, scaled down by 1/2, 1/4 or 1/8 so a phone
//    photo (4000 x 3000) becomes about screen size. Baseline JPEG only (no progressive), EXIF rotation ignored.
//  - Google Photos: the Picker API (the Library API no longer lists a user's photos since 2025).
//    1. OAuth "device flow": the screen shows google.com/device + a code (QR); the phone signs in.
//    2. A picker session: the screen shows its pickerUri as a QR; the phone picks photos in Google Photos.
//    3. The display downloads the picked photos (=w1024-h600) to the SD card, then deletes the session.
//    The refresh token stays in NVS, so "pick again" skips step 1.
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "cJSON.h"
#include "device.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "jpeg_decoder.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "photo";
#define DIR_SD "/sdcard/photos"
#define DIR_G "/sdcard/photos/google"
#define MAXP 400

static SemaphoreHandle_t s_mx;
static char (*s_path)[64];          // PSRAM: MAXP paths
static int s_np, s_nsd, s_ng;
static photo_info_t s_info;

typedef struct { int idx; uint16_t *px; int w, h; } slot_t;
static slot_t s_slot[2] = {{-1}, {-1}};
static volatile int s_want = -1;
static int s_next_slot;
static volatile bool s_google_go;

#define LOCK() xSemaphoreTake(s_mx, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mx)

// ---------- file list ----------
static bool is_jpeg(const char *n) {
    size_t l = strlen(n);
    return (l > 4 && !strcasecmp(n + l - 4, ".jpg")) || (l > 5 && !strcasecmp(n + l - 5, ".jpeg"));
}

static int scan_dir(const char *dir, int n) {
    DIR *d = opendir(dir);
    if (!d) return n;
    struct dirent *e;
    while ((e = readdir(d)) && n < MAXP)
        if (e->d_name[0] != '.' && is_jpeg(e->d_name) && strlen(dir) + strlen(e->d_name) + 2 < 64)
            snprintf(s_path[n++], 64, "%s/%s", dir, e->d_name);
    closedir(d);
    return n;
}

static void scan(void) {
    LOCK();
    s_nsd = scan_dir(DIR_SD, 0);
    s_np = scan_dir(DIR_G, s_nsd);
    s_ng = s_np - s_nsd;
    s_info.count = s_np;
    s_info.sd_count = s_nsd;
    s_info.google_count = s_ng;
    UNLOCK();
    ESP_LOGI(TAG, "%d photos (%d SD, %d Google)", s_np, s_nsd, s_ng);
}

// ---------- decoding ----------
static bool decode(const char *path, slot_t *sl) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *in = len > 0 && len < 12 * 1024 * 1024 ? heap_caps_malloc(len, MALLOC_CAP_SPIRAM) : NULL;
    bool ok = in && fread(in, 1, len, f) == (size_t)len;
    fclose(f);
    if (!ok) { free(in); return false; }
    esp_jpeg_image_cfg_t cfg = {.indata = in, .indata_size = len, .out_format = JPEG_IMAGE_FORMAT_RGB565,
                                .out_scale = JPEG_IMAGE_SCALE_0, .flags = {.swap_color_bytes = 0}};
    esp_jpeg_image_output_t info;
    if (esp_jpeg_get_image_info(&cfg, &info) != ESP_OK || !info.width) { free(in); return false; }
    // smallest picture that still covers 1024 x 600
    int sc = 0;
    while (sc < 3 && (info.width >> (sc + 1)) >= 1024 && (info.height >> (sc + 1)) >= 600) sc++;
    cfg.out_scale = (esp_jpeg_image_scale_t)sc;
    if (esp_jpeg_get_image_info(&cfg, &info) != ESP_OK) { free(in); return false; }   // size after scaling
    int w = info.width, h = info.height;
    size_t need = info.output_len ? info.output_len : (size_t)w * h * 2;
    if (sl->px && (size_t)sl->w * sl->h * 2 < need) { free(sl->px); sl->px = NULL; }
    if (!sl->px) sl->px = heap_caps_malloc(need, MALLOC_CAP_SPIRAM);
    if (!sl->px) { free(in); return false; }
    cfg.outbuf = (uint8_t *)sl->px;
    cfg.outbuf_size = need;
    esp_jpeg_image_output_t out;
    ok = esp_jpeg_decode(&cfg, &out) == ESP_OK;
    free(in);
    if (ok) { sl->w = out.width; sl->h = out.height; }
    else ESP_LOGW(TAG, "%s: cannot decode (progressive JPEG?)", path);
    return ok;
}

// ---------- Google Photos ----------
#define SCOPE "https://www.googleapis.com/auth/photospicker.mediaitems.readonly"
static char s_refresh[256], s_access[256];

static void set_state(int st, const char *url, const char *code) {
    LOCK();
    s_info.google_state = st;
    strlcpy(s_info.google_url, url ? url : "", sizeof s_info.google_url);
    strlcpy(s_info.google_code, code ? code : "", sizeof s_info.google_code);
    UNLOCK();
}

static void urlenc(char *out, int n, const char *in) {
    int k = 0;
    for (; *in && k < n - 4; in++) {
        if (isalnum((unsigned char)*in) || strchr("-_.~", *in)) out[k++] = *in;
        else k += snprintf(out + k, n - k, "%%%02X", (unsigned char)*in);
    }
    out[k] = 0;
}

static cJSON *post_form(const char *url, const char *form) {
    body_t b;
    int st = net_http("POST", url, NULL, "application/x-www-form-urlencoded", form, &b, 8192);
    cJSON *j = cJSON_Parse(b.buf);
    if (st != 200 && st != 428 && st != 400) ESP_LOGW(TAG, "%s: HTTP %d", url, st);
    free(b.buf);
    return j;
}

static bool refresh_access(void) {
    if (!s_refresh[0]) return false;
    char form[600], enc[300];
    urlenc(enc, sizeof enc, s_refresh);
    snprintf(form, sizeof form, "client_id=%s&client_secret=%s&refresh_token=%s&grant_type=refresh_token",
             CONFIG_HOMEDECK_GOOGLE_CLIENT_ID, CONFIG_HOMEDECK_GOOGLE_CLIENT_SECRET, enc);
    cJSON *j = post_form("https://oauth2.googleapis.com/token", form);
    const char *a = cJSON_GetStringValue(cJSON_GetObjectItem(j, "access_token"));
    if (a) strlcpy(s_access, a, sizeof s_access);
    cJSON_Delete(j);
    return a != NULL;
}

static bool device_sign_in(void) {
    char form[400];
    snprintf(form, sizeof form, "client_id=%s&scope=%s", CONFIG_HOMEDECK_GOOGLE_CLIENT_ID, SCOPE);
    cJSON *j = post_form("https://oauth2.googleapis.com/device/code", form);
    const char *dc = cJSON_GetStringValue(cJSON_GetObjectItem(j, "device_code"));
    const char *uc = cJSON_GetStringValue(cJSON_GetObjectItem(j, "user_code"));
    const char *vu = cJSON_GetStringValue(cJSON_GetObjectItem(j, "verification_url"));
    cJSON *iv = cJSON_GetObjectItem(j, "interval"), *ex = cJSON_GetObjectItem(j, "expires_in");
    if (!dc || !uc) { ESP_LOGW(TAG, "device code refused (client id? scope allowed?)"); cJSON_Delete(j); return false; }
    char device_code[200];
    strlcpy(device_code, dc, sizeof device_code);
    int interval = iv && cJSON_IsNumber(iv) ? iv->valueint : 5, left = ex && cJSON_IsNumber(ex) ? ex->valueint : 1800;
    set_state(1, vu ? vu : "https://www.google.com/device", uc);
    cJSON_Delete(j);
    for (; left > 0; left -= interval) {
        vTaskDelay(pdMS_TO_TICKS(interval * 1000));
        snprintf(form, sizeof form, "client_id=%s&client_secret=%s&device_code=%s"
                 "&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
                 CONFIG_HOMEDECK_GOOGLE_CLIENT_ID, CONFIG_HOMEDECK_GOOGLE_CLIENT_SECRET, device_code);
        j = post_form("https://oauth2.googleapis.com/token", form);
        const char *at = cJSON_GetStringValue(cJSON_GetObjectItem(j, "access_token"));
        const char *rt = cJSON_GetStringValue(cJSON_GetObjectItem(j, "refresh_token"));
        const char *err = cJSON_GetStringValue(cJSON_GetObjectItem(j, "error"));
        if (at) {
            strlcpy(s_access, at, sizeof s_access);
            if (rt) {
                strlcpy(s_refresh, rt, sizeof s_refresh);
                nvs_handle_t h;
                if (nvs_open("homedeck", NVS_READWRITE, &h) == ESP_OK) {
                    nvs_set_str(h, "g_refresh", s_refresh);
                    nvs_commit(h);
                    nvs_close(h);
                }
            }
            cJSON_Delete(j);
            return true;
        }
        if (err && !strcmp(err, "slow_down")) interval += 5;
        else if (err && strcmp(err, "authorization_pending")) { ESP_LOGW(TAG, "sign-in: %s", err); cJSON_Delete(j); return false; }
        cJSON_Delete(j);
    }
    return false;
}

static int parse_duration(const char *s) { return s ? atoi(s) : 5; }   // "5s" -> 5

static void google_run(void) {
    if (!CONFIG_HOMEDECK_GOOGLE_CLIENT_ID[0]) { ESP_LOGW(TAG, "no Google client id in menuconfig"); return; }
    if (!refresh_access() && !device_sign_in()) { set_state(s_ng ? 3 : 0, NULL, NULL); return; }
    // picker session
    body_t b;
    int st = net_http("POST", "https://photospicker.googleapis.com/v1/sessions", s_access, NULL, "{}", &b, 4096);
    cJSON *j = st == 200 ? cJSON_Parse(b.buf) : NULL;
    free(b.buf);
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItem(j, "id"));
    const char *uri = cJSON_GetStringValue(cJSON_GetObjectItem(j, "pickerUri"));
    if (!id || !uri) { ESP_LOGW(TAG, "picker session: HTTP %d", st); cJSON_Delete(j); set_state(s_ng ? 3 : 0, NULL, NULL); return; }
    char sid[80], url[256];
    strlcpy(sid, id, sizeof sid);
    set_state(2, uri, NULL);
    cJSON_Delete(j);
    // wait until the phone says Done (the session lives about 30 minutes)
    bool picked = false;
    for (int i = 0; i < 360 && !picked; i++) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        snprintf(url, sizeof url, "https://photospicker.googleapis.com/v1/sessions/%s", sid);
        st = net_http("GET", url, s_access, NULL, NULL, &b, 4096);
        j = st == 200 ? cJSON_Parse(b.buf) : NULL;
        free(b.buf);
        picked = cJSON_IsTrue(cJSON_GetObjectItem(j, "mediaItemsSet"));
        int wait = parse_duration(cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(j, "pollingConfig"), "pollInterval")));
        cJSON_Delete(j);
        if (st == 401) refresh_access();
        if (!picked && wait > 5) vTaskDelay(pdMS_TO_TICKS((wait - 5) * 1000));
    }
    if (!picked) { set_state(s_ng ? 3 : 0, NULL, NULL); return; }
    set_state(4, NULL, NULL);
    // replace the old copies with the new pick
    mkdir(DIR_SD, 0775);
    mkdir(DIR_G, 0775);
    DIR *d = opendir(DIR_G);
    struct dirent *e;
    char path[96];
    while (d && (e = readdir(d))) {
        snprintf(path, sizeof path, DIR_G "/%.40s", e->d_name);
        if (e->d_name[0] != '.') remove(path);
    }
    if (d) closedir(d);
    int saved = 0;
    char token[200] = "";
    do {
        snprintf(url, sizeof url, "https://photospicker.googleapis.com/v1/mediaItems?sessionId=%s&pageSize=100%s%s",
                 sid, token[0] ? "&pageToken=" : "", token);
        st = net_http("GET", url, s_access, NULL, NULL, &b, 256 * 1024);
        j = st == 200 ? cJSON_Parse(b.buf) : NULL;
        free(b.buf);
        token[0] = 0;
        const char *nt = cJSON_GetStringValue(cJSON_GetObjectItem(j, "nextPageToken"));
        if (nt) strlcpy(token, nt, sizeof token);
        cJSON *it;
        cJSON_ArrayForEach(it, cJSON_GetObjectItem(j, "mediaItems")) {
            const char *type = cJSON_GetStringValue(cJSON_GetObjectItem(it, "type"));
            const char *base = cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(it, "mediaFile"), "baseUrl"));
            if (!base || (type && strcmp(type, "PHOTO")) || saved >= MAXP - s_nsd) continue;
            char dl[600];
            snprintf(dl, sizeof dl, "%s=w1024-h600", base);   // a JPEG sized for the screen
            snprintf(path, sizeof path, DIR_G "/g%04d.jpg", saved);
            if (net_download(dl, s_access, path) == 200) saved++;
        }
        cJSON_Delete(j);
    } while (token[0]);
    snprintf(url, sizeof url, "https://photospicker.googleapis.com/v1/sessions/%s", sid);
    net_http("DELETE", url, s_access, NULL, NULL, &b, 1024);
    free(b.buf);
    ESP_LOGI(TAG, "Google Photos: %d photos saved", saved);
    scan();
    LOCK();
    s_info.synced = svc_now();
    UNLOCK();
    set_state(3, NULL, NULL);
}

// ---------- task ----------
static volatile bool s_rescan;
void photo_rescan(void) { s_rescan = true; }   // a phone uploaded a picture

static void photo_task(void *arg) {
    scan();
    for (;;) {
        if (s_rescan) {
            s_rescan = false;
            scan();
        }
        if (s_google_go) {
            s_google_go = false;
            google_run();
        }
        int want = s_want;
        if (want >= 0 && s_slot[0].idx != want && s_slot[1].idx != want) {
            char path[64];
            LOCK();
            bool have = want < s_np;
            if (have) strlcpy(path, s_path[want], sizeof path);
            UNLOCK();
            slot_t *sl = &s_slot[s_next_slot];
            // the UI only reads a slot after svc_photo returned true for it, and never the one being
            // replaced: it shows the other slot meanwhile
            LOCK();
            sl->idx = -1;
            UNLOCK();
            if (have && decode(path, sl)) {
                LOCK();
                sl->idx = want;
                s_next_slot ^= 1;
                UNLOCK();
            } else if (have) {
                LOCK();
                sl->idx = -2 - want;   // failed: remember, so the frame can skip it
                UNLOCK();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void photo_start(void) {
    s_mx = xSemaphoreCreateMutex();
    s_path = heap_caps_calloc(MAXP, 64, MALLOC_CAP_SPIRAM);
    nvs_handle_t h;
    size_t len = sizeof s_refresh;
    if (nvs_open("homedeck", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_str(h, "g_refresh", s_refresh, &len) != ESP_OK) s_refresh[0] = 0;
        nvs_close(h);
    }
    s_info.google_state = s_refresh[0] ? 3 : 0;
    xTaskCreatePinnedToCore(photo_task, "photo", 8192, NULL, 2, NULL, 0);
}

// ---------- svc.h ----------
void svc_photo_info(photo_info_t *o) {
    if (!s_mx) { memset(o, 0, sizeof *o); return; }
    LOCK();
    *o = s_info;
    UNLOCK();
}

bool svc_photo(int i, const uint16_t **px, int *w, int *h, char *cap, int cap_max) {
    if (!s_mx) return false;
    bool ok = false;
    LOCK();
    for (int k = 0; k < 2; k++)
        if (s_slot[k].idx == i) {
            *px = s_slot[k].px;
            *w = s_slot[k].w;
            *h = s_slot[k].h;
            ok = true;
        }
    if (!ok) s_want = i;   // the frame moves on by itself when a file never decodes
    if (ok && cap) {
        // caption = file name without the extension, "_" as spaces ("Langkawi_2026.jpg" -> "Langkawi 2026")
        const char *p = strrchr(s_path[i], '/');
        snprintf(cap, cap_max, "%s", p ? p + 1 : s_path[i]);
        char *dot = strrchr(cap, '.');
        if (dot) *dot = 0;
        for (char *c = cap; *c; c++) if (*c == '_') *c = ' ';
        if (i >= s_nsd || (cap[0] == 'g' && isdigit((unsigned char)cap[1]))) cap[0] = 0;   // Google copies: no name
    }
    UNLOCK();
    return ok;
}

void svc_photo_google_start(void) { s_google_go = true; }
