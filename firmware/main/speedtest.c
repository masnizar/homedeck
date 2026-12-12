// Internet speed test with Cloudflare's public speed test endpoints (the ones speed.cloudflare.com uses):
//   ping      GET  /__down?bytes=0, 8 times on one connection; the server's own time (Server-Timing) is taken off
//   download  GET  /__down?bytes=25000000 for 8 s (more requests on a fast line)
//   upload    POST /__up with 1 MB bodies for 8 s
// The first second of download and upload is not counted (TCP is still speeding up). The result is what this
// display gets over its own Wi-Fi with TLS, so a phone or a PC on a cable may get more.
// The last SPEED_HIST results stay in NVS ("speed"/"hist").
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "device.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

static const char *TAG = "speed";
#define HOST "https://speed.cloudflare.com"
#define PHASE_US (8 * 1000000LL)
#define SKIP_US 1000000LL
#define BUF (16 * 1024)
#define UP_BODY (1024 * 1024)

static SemaphoreHandle_t s_mx;
static speed_t s_sp;
static volatile bool s_running;
static int64_t s_t0;                // start of the whole test (us)
static float s_srv_ms;              // Server-Timing of the last answer

static int64_t us(void) { return esp_timer_get_time(); }

static void lock(void) { xSemaphoreTake(s_mx, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_mx); }

static void hist_io(bool save) {
    nvs_handle_t h;
    if (nvs_open("speed", save ? NVS_READWRITE : NVS_READONLY, &h) != ESP_OK) return;
    if (save) {
        nvs_set_blob(h, "hist", s_sp.hist, sizeof(speed_result_t) * s_sp.nhist);
        nvs_commit(h);
    } else {
        size_t len = sizeof s_sp.hist;
        if (nvs_get_blob(h, "hist", s_sp.hist, &len) == ESP_OK) s_sp.nhist = (int)(len / sizeof(speed_result_t));
    }
    nvs_close(h);
}

static void init(void) {
    if (s_mx) return;
    s_mx = xSemaphoreCreateMutex();
    hist_io(false);
}

static esp_err_t on_http(esp_http_client_event_t *e) {
    if (e->event_id != HTTP_EVENT_ON_HEADER) return ESP_OK;
    if (!strcasecmp(e->header_key, "cf-ray")) {   // "8f2c0b6d5a1e4c21-KUL": the data centre after the dash
        const char *d = strrchr(e->header_value, '-');
        if (d) {
            lock();
            snprintf(s_sp.server, sizeof s_sp.server, "%s", d + 1);
            unlock();
        }
    } else if (!strcasecmp(e->header_key, "server-timing")) {   // "cfRequestDuration;dur=1.2"
        const char *d = strstr(e->header_value, "dur=");
        s_srv_ms = d ? (float)atof(d + 4) : 0;
    }
    return ESP_OK;
}

static void progress(int state, int64_t phase_start, int from, int to, float mbps) {
    int64_t t = us() - phase_start;
    int pct = from + (int)((to - from) * (t > PHASE_US ? PHASE_US : t) / PHASE_US);
    lock();
    s_sp.state = state;
    s_sp.pct = pct;
    s_sp.now_mbps = mbps;
    unlock();
}

static float mbps(int64_t bytes, int64_t dt_us) { return dt_us > 0 ? (float)bytes * 8.0f / (float)dt_us : 0; }

static int cmp_f(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

static bool do_ping(esp_http_client_handle_t h) {
    float ms[8];
    int n = 0;
    esp_http_client_set_url(h, HOST "/__down?bytes=0");
    if (esp_http_client_perform(h) != ESP_OK) return false;   // the first request sets up TLS: not counted
    for (int i = 0; i < 8; i++) {
        int64_t t = us();
        if (esp_http_client_perform(h) != ESP_OK) continue;
        float v = (float)(us() - t) / 1000.0f - s_srv_ms;
        ms[n++] = v < 0.1f ? 0.1f : v;
        progress(SPEED_PING, s_t0, 0, 10, 0);
    }
    if (n < 3) return false;
    float jit = 0;
    for (int i = 1; i < n; i++) jit += ms[i] > ms[i - 1] ? ms[i] - ms[i - 1] : ms[i - 1] - ms[i];
    qsort(ms, n, sizeof ms[0], cmp_f);
    lock();
    s_sp.cur.ping_ms = ms[n / 2];
    s_sp.cur.jitter_ms = jit / (n - 1);
    unlock();
    return true;
}

static bool do_down(esp_http_client_handle_t h, char *buf) {
    int64_t start = us(), mark = 0, total = 0, at_mark = 0;
    esp_http_client_set_method(h, HTTP_METHOD_GET);
    while (us() - start < PHASE_US) {
        esp_http_client_set_url(h, HOST "/__down?bytes=25000000");
        if (esp_http_client_open(h, 0) != ESP_OK) return false;
        esp_http_client_fetch_headers(h);
        if (esp_http_client_get_status_code(h) != 200) {
            esp_http_client_close(h);
            return false;
        }
        for (;;) {
            int r = esp_http_client_read(h, buf, BUF);
            if (r <= 0) break;
            total += r;
            int64_t t = us() - start;
            if (!mark && t >= SKIP_US) mark = t, at_mark = total;
            progress(SPEED_DOWN, start, 10, 55, mark ? mbps(total - at_mark, t - mark) : mbps(total, t));
            if (t >= PHASE_US) break;
        }
        esp_http_client_close(h);   // a request cut off at the end: the connection is not reused
    }
    int64_t t = us() - start;
    float v = mark && t > mark ? mbps(total - at_mark, t - mark) : mbps(total, t);
    lock();
    s_sp.cur.down_mbps = v;
    unlock();
    return total > 0;
}

static bool do_up(esp_http_client_handle_t h, char *buf) {
    int64_t start = us(), mark = 0, total = 0, at_mark = 0;
    esp_fill_random(buf, BUF);   // not compressible
    esp_http_client_set_method(h, HTTP_METHOD_POST);
    esp_http_client_set_header(h, "Content-Type", "application/octet-stream");
    bool cut = false;
    while (!cut && us() - start < PHASE_US) {
        esp_http_client_set_url(h, HOST "/__up");
        if (esp_http_client_open(h, UP_BODY) != ESP_OK) return false;
        int sent = 0;
        while (sent < UP_BODY) {
            int n = esp_http_client_write(h, buf, UP_BODY - sent < BUF ? UP_BODY - sent : BUF);
            if (n <= 0) break;
            sent += n;
            total += n;
            int64_t t = us() - start;
            if (!mark && t >= SKIP_US) mark = t, at_mark = total;
            progress(SPEED_UP, start, 55, 100, mark ? mbps(total - at_mark, t - mark) : mbps(total, t));
            if (t >= PHASE_US) {
                cut = true;
                break;
            }
        }
        if (!cut && sent == UP_BODY) {
            esp_http_client_fetch_headers(h);
            esp_http_client_flush_response(h, NULL);
        }
        esp_http_client_close(h);
        if (!cut && sent < UP_BODY) return false;
    }
    int64_t t = us() - start;
    float v = mark && t > mark ? mbps(total - at_mark, t - mark) : mbps(total, t);
    lock();
    s_sp.cur.up_mbps = v;
    unlock();
    return total > 0;
}

static void finish(int state, int err) {
    lock();
    s_sp.state = state;
    s_sp.err = err;
    s_sp.now_mbps = 0;
    s_sp.pct = 100;
    if (state == SPEED_DONE) {
        memmove(&s_sp.hist[1], &s_sp.hist[0], sizeof s_sp.hist[0] * (SPEED_HIST - 1));
        s_sp.hist[0] = s_sp.cur;
        if (s_sp.nhist < SPEED_HIST) s_sp.nhist++;
        hist_io(true);
    }
    unlock();
    s_running = false;
}

static void task(void *arg) {
    (void)arg;
    char *buf = heap_caps_malloc(BUF, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    esp_http_client_config_t c = {
        .url = HOST "/__down?bytes=0", .event_handler = on_http, .timeout_ms = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach, .buffer_size = BUF, .buffer_size_tx = 2048,
        .user_agent = "HomeDeck speed test",
    };
    esp_http_client_handle_t h = buf ? esp_http_client_init(&c) : NULL;
    if (!h) {
        finish(SPEED_FAIL, SPEED_ERR_BROKEN);
    } else if (!do_ping(h)) {
        ESP_LOGW(TAG, "ping failed");
        finish(SPEED_FAIL, SPEED_ERR_SERVER);
    } else if (!do_down(h, buf) || !do_up(h, buf)) {
        ESP_LOGW(TAG, "transfer failed");
        finish(SPEED_FAIL, SPEED_ERR_BROKEN);
    } else {
        ESP_LOGI(TAG, "ping %.1f ms, down %.1f, up %.1f Mbit/s", s_sp.cur.ping_ms, s_sp.cur.down_mbps, s_sp.cur.up_mbps);
        finish(SPEED_DONE, SPEED_ERR_NONE);
    }
    if (h) esp_http_client_cleanup(h);
    free(buf);
    vTaskDelete(NULL);
}

void svc_speed_start(void) {
    init();
    if (s_running) return;
    lock();
    memset(&s_sp.cur, 0, sizeof s_sp.cur);
    s_sp.cur.when = svc_now();
    s_sp.pct = 0;
    s_sp.now_mbps = 0;
    s_sp.err = SPEED_ERR_NONE;
    s_sp.state = SPEED_PING;
    unlock();
    if (!net_wifi_up()) {
        finish(SPEED_FAIL, SPEED_ERR_WIFI);
        return;
    }
    s_running = true;
    s_t0 = us();
    if (xTaskCreatePinnedToCore(task, "speed", 10240, NULL, 4, NULL, 1) != pdPASS) finish(SPEED_FAIL, SPEED_ERR_BROKEN);
}

void svc_speed(speed_t *out) {
    init();
    lock();
    *out = s_sp;
    unlock();
}
