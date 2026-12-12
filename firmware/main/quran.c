// Quran player on the device: MP3 from /sdcard/quran/NNN.mp3 (001..114) when the file is there, otherwise
// streamed from cdn.mp3quran.net (the reciter folders below). Decoded by espressif/esp_audio_codec's simple
// decoder and played through sound.c. The azan pauses it (quran_interrupt).
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "device.h"
#include "esp_audio_simple_dec.h"
#include "esp_audio_simple_dec_default.h"
#include "esp_audio_dec_default.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "quran";
// same order as RECITER[] in components/homedeck_ui/quran_data.c
static const char *const FOLDER[] = {"mishary-alafasy/r1", "saad-ghamdi/r1", "saud-shuraim/r1",
                                     "abubakr-shatri/r1", "maher-muaiqly/r1", "muhammad-minshawi/r1"};

static volatile int s_cmd_surah = -1;   // >= 0: a new request (0 = stop)
static volatile bool s_pause, s_loading, s_offline;
static volatile int s_surah, s_pos_s, s_len_s;
static volatile int64_t s_sleep_until_us;
static char s_err[48];

// ---------- one surah ----------
typedef struct {
    FILE *f;
    esp_http_client_handle_t h;
    int total;           // bytes, 0 = unknown
} src_t;

static bool src_open(src_t *s, int surah, int offset) {
    memset(s, 0, sizeof *s);
    char path[48];
    snprintf(path, sizeof path, "/sdcard/quran/%03d.mp3", surah);
    struct stat st;
    if (stat(path, &st) == 0 && (s->f = fopen(path, "rb"))) {
        s->total = (int)st.st_size;
        fseek(s->f, offset, SEEK_SET);
        s_offline = true;
        return true;
    }
    s_offline = false;
    char url[128];
    int r = svc_settings()->quran_reciter;
    snprintf(url, sizeof url, "https://cdn.mp3quran.net/audio/%s/%03d.mp3", FOLDER[r >= 0 && r < 6 ? r : 0], surah);
    esp_http_client_config_t c = {.url = url, .timeout_ms = 15000, .crt_bundle_attach = esp_crt_bundle_attach,
                                  .buffer_size = 8192};
    s->h = esp_http_client_init(&c);
    if (offset) {
        char range[40];
        snprintf(range, sizeof range, "bytes=%d-", offset);
        esp_http_client_set_header(s->h, "Range", range);
    }
    if (esp_http_client_open(s->h, 0) != ESP_OK) goto fail;
    int64_t len = esp_http_client_fetch_headers(s->h);
    int status = esp_http_client_get_status_code(s->h);
    if (status != 200 && status != 206) { ESP_LOGW(TAG, "%s: HTTP %d", url, status); goto fail; }
    s->total = len > 0 ? (int)len + offset : 0;
    return true;
fail:
    esp_http_client_cleanup(s->h);
    s->h = NULL;
    return false;
}

static int src_read(src_t *s, uint8_t *buf, int n) {
    if (s->f) return (int)fread(buf, 1, n, s->f);
    return s->h ? esp_http_client_read(s->h, (char *)buf, n) : -1;
}

static void src_close(src_t *s) {
    if (s->f) fclose(s->f);
    if (s->h) { esp_http_client_close(s->h); esp_http_client_cleanup(s->h); }
    memset(s, 0, sizeof *s);
}

// returns the next surah to play (0 = stop)
static int play(int surah) {
    s_surah = surah;
    s_pos_s = 0;
    s_len_s = 0;
    s_err[0] = 0;
    s_loading = true;
    src_t src;
    int offset = 0, next = 0;
    if (!src_open(&src, surah, 0)) {
        strlcpy(s_err, "No internet and no SD file", sizeof s_err);
        s_loading = false;
        return 0;
    }
    esp_audio_simple_dec_cfg_t cfg = {.dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_MP3};
    esp_audio_simple_dec_handle_t dec = NULL;
    if (esp_audio_simple_dec_open(&cfg, &dec) != ESP_AUDIO_ERR_OK) {
        strlcpy(s_err, "MP3 decoder failed", sizeof s_err);
        src_close(&src);
        s_loading = false;
        return 0;
    }
    const int IN = 8192;
    uint8_t *in = heap_caps_malloc(IN, MALLOC_CAP_SPIRAM);
    int out_cap = 4608 * 2;
    uint8_t *out = heap_caps_malloc(out_cap, MALLOC_CAP_SPIRAM);
    bool pcm = false;
    int rate = 0, ch = 0, vol = -1;
    int64_t frames = 0;
    for (;;) {
        if (s_cmd_surah >= 0) { next = -1; break; }             // a new request: the task picks it up
        if (s_sleep_until_us && esp_timer_get_time() > s_sleep_until_us) { s_sleep_until_us = 0; s_pause = true; }
        if (s_pause) {                                          // pause: free the speaker (azan may need it)
            if (pcm) { sound_pcm_end(); pcm = false; }
            src_close(&src);
            while (s_pause && s_cmd_surah < 0) vTaskDelay(pdMS_TO_TICKS(200));
            if (s_cmd_surah >= 0) { next = -1; break; }
            if (!src_open(&src, surah, offset)) { strlcpy(s_err, "Stream lost", sizeof s_err); break; }
            esp_audio_simple_dec_reset(dec);                    // resync on the next MP3 frame
        }
        int n = src_read(&src, in, IN);
        if (n <= 0) {   // end of the surah (or the stream broke: try once to continue where it stopped)
            if (!src.f && src.total && offset < src.total - 4096) {
                src_close(&src);
                if (src_open(&src, surah, offset)) continue;
            }
            next = svc_settings()->quran_next && surah < 114 ? surah + 1 : 0;
            break;
        }
        offset += n;
        esp_audio_simple_dec_raw_t raw = {.buffer = in, .len = (uint32_t)n};
        while (raw.len) {
            esp_audio_simple_dec_out_t o = {.buffer = out, .len = (uint32_t)out_cap};
            esp_audio_err_t r = esp_audio_simple_dec_process(dec, &raw, &o);
            if (r == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
                free(out);
                out_cap = (int)o.needed_size;
                out = heap_caps_malloc(out_cap, MALLOC_CAP_SPIRAM);
                if (!out) break;
                continue;
            }
            if (r != ESP_AUDIO_ERR_OK) break;
            if (o.decoded_size) {
                esp_audio_simple_dec_info_t info;
                esp_audio_simple_dec_get_info(dec, &info);
                int v = svc_settings()->quran_vol;
                if (!pcm || (int)info.sample_rate != rate || info.channel != ch || v != vol) {
                    if (pcm) sound_pcm_end();
                    rate = (int)info.sample_rate;
                    ch = info.channel;
                    vol = v;
                    pcm = sound_pcm_begin(rate, ch, vol);
                    s_loading = false;
                }
                if (pcm) sound_pcm_write(o.buffer, (int)o.decoded_size);
                frames += o.decoded_size / (ch * 2);
                s_pos_s = rate ? (int)(frames / rate) : 0;
                // length from the bytes per second so far (128 kbps files: about 16000 bytes/s)
                if (src.total && s_pos_s > 3) s_len_s = (int)((int64_t)src.total * s_pos_s / offset);
            }
            raw.buffer += raw.consumed;
            raw.len -= raw.consumed;
        }
    }
    if (pcm) sound_pcm_end();
    esp_audio_simple_dec_close(dec);
    src_close(&src);
    free(in);
    free(out);
    s_loading = false;
    return next;
}

static void quran_task(void *arg) {
    int next = 0;
    for (;;) {
        if (s_cmd_surah >= 0) {
            next = s_cmd_surah;
            s_cmd_surah = -1;
            s_pause = false;
        }
        if (next > 0) {
            int n = play(next);
            next = n > 0 ? n : 0;
            if (n == 0 && !s_err[0]) s_surah = 0;
            continue;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void quran_start(void) {
    esp_audio_dec_register_default();
    esp_audio_simple_dec_register_default();
    xTaskCreatePinnedToCore(quran_task, "quran", 8192, NULL, 3, NULL, 1);
}

void quran_interrupt(void) {
    if (s_surah && !s_pause) s_pause = true;
}

// ---------- svc.h ----------
void svc_quran(quran_t *o) {
    memset(o, 0, sizeof *o);
    o->surah = s_cmd_surah > 0 ? s_cmd_surah : s_surah;
    o->loading = s_loading || s_cmd_surah > 0;
    o->playing = o->surah && !s_pause && !o->loading;
    o->pos_s = s_pos_s;
    o->len_s = s_len_s;
    o->offline = s_offline;
    int64_t left = s_sleep_until_us ? (s_sleep_until_us - esp_timer_get_time()) / 1000000 : 0;
    o->sleep_left_s = left > 0 ? (int)left : 0;
    strlcpy(o->err, s_err, sizeof o->err);
}

void svc_quran_play(int surah) {
    if (surah < 0 || surah > 114) return;
    s_cmd_surah = surah;
    if (!surah) s_surah = 0;
}

void svc_quran_pause(bool pause) { s_pause = pause; }

void svc_quran_sleep(int minutes) {
    s_sleep_until_us = minutes ? esp_timer_get_time() + (int64_t)minutes * 60 * 1000000 : 0;
}
