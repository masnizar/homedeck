// Sound on the ES8389 codec + NS4150 amplifiers: generated tones (click, chime, reminder) and
// azan recordings as WAV files from the SD card (/sdcard/azan/*.wav, 16-bit PCM, mono or stereo).
// Everything plays in one task, never on the UI thread.
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "device.h"
#include "esp_board_manager.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#if __has_include("dev_audio_codec.h")
#include "dev_audio_codec.h"
#include "esp_codec_dev.h"
#define HAVE_CODEC 1
#endif

static const char *TAG = "sound";
#define TONE_RATE 48000   // board_peripherals.yaml: I2S TDM 48 kHz, no MCLK
#define AZAN_DIR "/sdcard/azan"

typedef struct { int kind; int file; int vol; } job_t;   // kind -1 = WAV file
static QueueHandle_t s_q;
static SemaphoreHandle_t s_audio;   // one player at a time: tones/azan (sound_task) or quran.c
static volatile bool s_stop;
static volatile int s_progress = -1;
static char s_names[8][32];
static int s_nfiles;

#ifdef HAVE_CODEC
static dev_audio_codec_handles_t *s_codec;
static int s_rate, s_ch;

static bool codec_format(int rate, int ch) {
    if (rate == s_rate && ch == s_ch) return true;
    if (s_rate) esp_codec_dev_close(s_codec->codec_dev);
    esp_codec_dev_sample_info_t f = {.sample_rate = rate, .channel = ch, .bits_per_sample = 16,
                                     .channel_mask = ch == 2 ? 3 : 1, .mclk_multiple = 256};
    if (esp_codec_dev_open(s_codec->codec_dev, &f) != ESP_CODEC_DEV_OK) { s_rate = 0; return false; }
    s_rate = rate;
    s_ch = ch;
    return true;
}

static void set_volume(int pct) {
    // Guition's test: ES8389 without MCLK stays silent below ~60 on the codec scale
    esp_codec_dev_set_out_vol(s_codec->codec_dev, pct <= 0 ? 0 : 55 + pct * 45 / 100);
}

static void note(int16_t *buf, int frames, float hz, float vol) {
    for (int i = 0; i < frames; i++) {
        float t = (float)i / TONE_RATE, env = fminf(1.0f, i / 240.0f) * expf(-3.0f * t / (frames / (float)TONE_RATE));
        int16_t v = (int16_t)(sinf(2 * 3.14159265f * hz * t) * vol * env * 32767);
        buf[2 * i] = buf[2 * i + 1] = v;
    }
}

static void play_tone(int kind) {
    static const float click[] = {2000}, chime[] = {880, 1108.7f, 1318.5f}, remind[] = {659.3f, 784, 987.8f, 784};
    const float *seq = kind == 0 ? click : kind == 1 ? chime : remind;
    int n = kind == 0 ? 1 : kind == 1 ? 3 : 4, ms = kind == 0 ? 25 : 260, frames = TONE_RATE * ms / 1000;
    if (!codec_format(TONE_RATE, 2)) return;
    set_volume(kind == 0 ? 40 : 70);
    int16_t *buf = heap_caps_malloc(frames * 4, MALLOC_CAP_SPIRAM);
    if (!buf) return;
    for (int i = 0; i < n; i++) {
        note(buf, frames, seq[i], kind == 0 ? 0.25f : 0.5f);
        esp_codec_dev_write(s_codec->codec_dev, buf, frames * 4);
    }
    free(buf);
}

// minimal RIFF/WAVE reader: finds "fmt " and "data", accepts 16-bit PCM only
static void play_wav(int file, int vol) {
    if (file < 0 || file >= s_nfiles) return;
    char path[96];
    snprintf(path, sizeof path, AZAN_DIR "/%s.wav", s_names[file]);
    FILE *f = fopen(path, "rb");
    if (!f) { ESP_LOGW(TAG, "cannot open %s", path); return; }
    uint8_t h[12];
    uint32_t rate = 0, data_len = 0;
    uint16_t fmt = 0, ch = 0, bits = 0;
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) goto done;
    for (;;) {
        uint8_t c[8];
        if (fread(c, 1, 8, f) != 8) goto done;
        uint32_t len = c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24;
        if (!memcmp(c, "fmt ", 4)) {
            uint8_t x[16];
            if (fread(x, 1, 16, f) != 16) goto done;
            fmt = x[0] | x[1] << 8; ch = x[2] | x[3] << 8;
            rate = x[4] | x[5] << 8 | x[6] << 16 | (uint32_t)x[7] << 24; bits = x[14] | x[15] << 8;
            fseek(f, len - 16 + (len & 1), SEEK_CUR);
        } else if (!memcmp(c, "data", 4)) {
            data_len = len;
            break;
        } else {
            fseek(f, len + (len & 1), SEEK_CUR);
        }
    }
    if (fmt != 1 || bits != 16 || (ch != 1 && ch != 2) || !codec_format((int)rate, ch)) {
        ESP_LOGW(TAG, "%s: need 16-bit PCM WAV (got fmt %u, %u bit, %u ch)", path, fmt, bits, ch);
        goto done;
    }
    set_volume(vol);
    const size_t chunk = 4096;
    uint8_t *buf = heap_caps_malloc(chunk, MALLOC_CAP_SPIRAM);
    uint32_t done_bytes = 0;
    s_stop = false;
    while (buf && !s_stop && done_bytes < data_len) {
        size_t n = fread(buf, 1, chunk, f);
        if (!n) break;
        esp_codec_dev_write(s_codec->codec_dev, buf, n);
        done_bytes += n;
        s_progress = (int)((uint64_t)done_bytes * 100 / data_len);
    }
    free(buf);
done:
    fclose(f);
}
#endif

static void sound_task(void *arg) {
    job_t j;
    for (;;)
        if (xQueueReceive(s_q, &j, portMAX_DELAY)) {
#ifdef HAVE_CODEC
            if (!s_codec) continue;
            xSemaphoreTake(s_audio, portMAX_DELAY);
            if (j.kind >= 0) play_tone(j.kind);
            else { s_progress = 0; play_wav(j.file, j.vol); s_progress = -1; }
            xSemaphoreGive(s_audio);
#endif
        }
}

int sound_azan_list(char names[][32], int max) {
    int n = s_nfiles < max ? s_nfiles : max;
    memcpy(names, s_names, sizeof s_names[0] * n);
    return n;
}

static void scan_files(void) {
    DIR *d = opendir(AZAN_DIR);
    s_nfiles = 0;
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) && s_nfiles < 8) {
        size_t l = strlen(e->d_name);
        if (l > 4 && l < 36 && !strcasecmp(e->d_name + l - 4, ".wav")) {
            snprintf(s_names[s_nfiles], 32, "%.*s", (int)(l - 4), e->d_name);
            s_nfiles++;
        }
    }
    closedir(d);
    ESP_LOGI(TAG, "%d azan files on the SD card", s_nfiles);
}

void sound_init(void) {
    s_q = xQueueCreate(4, sizeof(job_t));
    s_audio = xSemaphoreCreateMutex();
    if (esp_board_manager_check_name("fs_sdcard") && esp_board_manager_init_device_by_name("fs_sdcard") == ESP_OK)
        scan_files();
    else ESP_LOGW(TAG, "no SD card");
#ifdef HAVE_CODEC
    if (esp_board_manager_init_device_by_name("audio_dac") != ESP_OK ||
        esp_board_manager_get_device_handle("audio_dac", (void **)&s_codec) != ESP_OK || !s_codec || !codec_format(TONE_RATE, 2)) {
        ESP_LOGE(TAG, "codec not available");
        s_codec = NULL;
    }
#endif
    xTaskCreatePinnedToCore(sound_task, "sound", 6144, NULL, 2, NULL, 1);
}

void sound_play(int kind) {
    job_t j = {kind, 0, 0};
    if (s_q) xQueueSend(s_q, &j, 0);
}

void sound_play_azan(int file, int vol) {
    if (file < 0) { s_stop = true; return; }
    s_stop = true;  // stop whatever plays, then queue the new one
    quran_interrupt();
    job_t j = {-1, file, vol};
    if (s_q) xQueueSend(s_q, &j, 0);
}

int sound_progress(void) { return s_progress; }

#ifdef HAVE_CODEC
int sound_rate(void) { return s_rate ? s_rate : TONE_RATE; }   // the I2S bus rate (the microphones share it)
#else
int sound_rate(void) { return TONE_RATE; }
#endif

// ---------- raw PCM for the Quran player ----------
bool sound_pcm_begin(int rate, int ch, int volume) {
#ifdef HAVE_CODEC
    if (!s_codec) return false;
    xSemaphoreTake(s_audio, portMAX_DELAY);
    if (!codec_format(rate, ch)) { xSemaphoreGive(s_audio); return false; }
    set_volume(volume);
    return true;
#else
    (void)rate; (void)ch; (void)volume;
    return false;
#endif
}

void sound_pcm_write(const void *pcm, int bytes) {
#ifdef HAVE_CODEC
    esp_codec_dev_write(s_codec->codec_dev, (void *)pcm, bytes);
#endif
}

void sound_pcm_end(void) {
#ifdef HAVE_CODEC
    xSemaphoreGive(s_audio);
#endif
}
