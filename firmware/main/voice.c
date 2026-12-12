// Voice on the device. Two ES8389 microphones (+ the playback reference) -> ESP-SR audio front end
// (noise suppression, echo cancelling, VAD) -> WakeNet10 wake word ("Hi ESP" or another from
// VOICE_WAKE) -> MultiNet7 English commands (VOICE_CMDS: the id is the index). Settings > Voice can add
// Google Speech-to-Text for anything not in the list (also Malay / Indonesian), or use Google only.
// The text goes to the UI through svc_voice_take(); voice_answer() (app_voice.c) does the rest.
//
// UNTESTED ON HARDWARE. Points to check first on the board:
//  - ESP-SR support for the ESP32-S31 is "preliminary" (esp-sr 2.6.x).
//  - The microphones and the speaker share one I2S bus (board files: TDM, 4 slots in: MIC1, MIC2,
//    reference, unused). The bus runs at the playback rate (48 kHz for tones); the microphones are read
//    at that rate and reduced to 16 kHz here. While something plays at a rate that is not a multiple of
//    16 kHz (44.1 kHz MP3), listening pauses.
//  - AFE_FORMAT must match the slot order the codec gives (Guition's test opens 4 channels).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "device.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "ui.h"

#if __has_include("esp_afe_sr_models.h") && __has_include("dev_audio_codec.h")
#define HAVE_SR 1
#include "dev_audio_codec.h"
#include "esp_afe_config.h"
#include "esp_afe_sr_models.h"
#include "esp_board_manager.h"
#include "esp_codec_dev.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "esp_wn_models.h"
#include "model_path.h"
#endif

static const char *TAG = "voice";
#define AFE_FORMAT "MMRN"       // codec slots: MIC1, MIC2, playback reference, unused
#define MIC_CH 4
#define REC_MAX_S 8             // longest phrase sent to Google
#define LISTEN_MS 6000          // MultiNet gives up after this
#define SPEAK_MS 2500           // "Answering" shown this long

static SemaphoreHandle_t s_mx;
static volatile int s_state = VOICE_OFF, s_level;
static volatile bool s_tap;
static char s_heard[96], s_note[80], s_take[96];
static volatile bool s_take_ready;
static int64_t s_speak_until;

static void set_note(const char *fmt, const char *a) {
    xSemaphoreTake(s_mx, portMAX_DELAY);
    snprintf(s_note, sizeof s_note, fmt, a ? a : "");
    xSemaphoreGive(s_mx);
}

#ifdef HAVE_SR
static void deliver(const char *text) {   // a phrase for the UI to answer
    xSemaphoreTake(s_mx, portMAX_DELAY);
    snprintf(s_take, sizeof s_take, "%s", text);
    snprintf(s_heard, sizeof s_heard, "%s", text);
    s_note[0] = 0;
    s_take_ready = true;
    xSemaphoreGive(s_mx);
    s_speak_until = esp_log_timestamp() + SPEAK_MS;
    s_state = VOICE_SPEAK;
}

#endif

// ---------- the UI side (called on the LVGL thread) ----------
void svc_voice(voice_t *o) {
    memset(o, 0, sizeof *o);
    if (!s_mx) { o->state = VOICE_OFF; snprintf(o->note, sizeof o->note, "Voice is not started"); return; }
    if (s_state == VOICE_SPEAK && esp_log_timestamp() > s_speak_until) s_state = VOICE_IDLE;
    o->state = s_state;
    o->level = s_level;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    snprintf(o->heard, sizeof o->heard, "%s", s_heard);
    snprintf(o->note, sizeof o->note, "%s", s_note);
    xSemaphoreGive(s_mx);
}

void svc_voice_start(void) {   // the microphone button: listen now, no wake word needed
    if (s_state == VOICE_IDLE) s_tap = true;
}

bool svc_voice_take(char *text, int max) {
    if (!s_take_ready || !s_mx) return false;
    xSemaphoreTake(s_mx, portMAX_DELAY);
    snprintf(text, max, "%s", s_take);
    s_take_ready = false;
    xSemaphoreGive(s_mx);
    return true;
}

#ifdef HAVE_SR
// ---------- Google Speech-to-Text (v1 REST, API key) ----------
static int16_t *s_rec;          // 16 kHz mono, the phrase after the wake word / tap
static volatile int s_rec_n;

static void google_task(void *arg) {
    (void)arg;
    const settings_t *st = svc_settings();
    int n = s_rec_n;
    size_t b64 = 0;
    mbedtls_base64_encode(NULL, 0, &b64, (const unsigned char *)s_rec, n * 2);
    char *body = heap_caps_malloc(b64 + 512, MALLOC_CAP_SPIRAM);
    if (!body) { set_note("Out of memory for Google", NULL); s_state = VOICE_IDLE; vTaskDelete(NULL); return; }
    // English first; Malay and Indonesian as alternatives (only with the command_and_search model)
    const char *lang = st->country == COUNTRY_ID || st->lang == LANG_ID ? "\"languageCode\":\"id-ID\",\"alternativeLanguageCodes\":[\"en-US\",\"ms-MY\"]"
                                                 : "\"languageCode\":\"en-US\",\"alternativeLanguageCodes\":[\"ms-MY\",\"id-ID\"]";
    int k = snprintf(body, 512, "{\"config\":{\"encoding\":\"LINEAR16\",\"sampleRateHertz\":16000,%s,"
                     "\"model\":\"command_and_search\",\"maxAlternatives\":1},\"audio\":{\"content\":\"", lang);
    size_t w = 0;
    mbedtls_base64_encode((unsigned char *)body + k, b64 + 1, &w, (const unsigned char *)s_rec, n * 2);
    strcpy(body + k + w, "\"}}");
    char url[160];
    snprintf(url, sizeof url, "https://speech.googleapis.com/v1/speech:recognize?key=%s", st->google_key);
    body_t r;
    int code = net_http("POST", url, NULL, "application/json", body, &r, 16 * 1024);
    free(body);
    char text[96] = "";
    cJSON *j = code == 200 ? cJSON_Parse(r.buf) : NULL;
    cJSON *res = j ? cJSON_GetArrayItem(cJSON_GetObjectItem(j, "results"), 0) : NULL;
    cJSON *alt = res ? cJSON_GetArrayItem(cJSON_GetObjectItem(res, "alternatives"), 0) : NULL;
    cJSON *tr = alt ? cJSON_GetObjectItem(alt, "transcript") : NULL;
    if (cJSON_IsString(tr)) snprintf(text, sizeof text, "%s", tr->valuestring);
    cJSON_Delete(j);
    free(r.buf);
    if (text[0]) deliver(text);
    else {
        char why[48];
        snprintf(why, sizeof why, code == 200 ? "Google heard nothing" : code < 0 ? "Google: no internet" : "Google: HTTP %d%s",
                 code, code == 400 || code == 403 ? " (check the key)" : "");
        set_note("%s", why);
        s_state = VOICE_IDLE;
    }
    ESP_LOGI(TAG, "google: HTTP %d, %d samples -> \"%s\"", code, n, text);
    vTaskDelete(NULL);
}

static bool google_ready(void) {
    const settings_t *st = svc_settings();
    return st->voice_engine != SPEECH_OFFLINE && strlen(st->google_key) > 10 && net_wifi_up();
}

// ---------- ESP-SR ----------
static srmodel_list_t *s_models;
static const esp_afe_sr_iface_t *s_afe;
static esp_afe_sr_data_t *s_afe_data;
static esp_mn_iface_t *s_mn;
static model_iface_data_t *s_mn_data;
static dev_audio_codec_handles_t *s_mic;
static volatile bool s_ready;   // the feed task may run
static int s_mic_rate;
static int s_built_wake = -2;   // the wake word setting the AFE was built for
static bool s_wn_on;            // WakeNet is in the AFE (false: tap only, or the model is missing)

static bool mic_open(int rate) {
    if (s_mic_rate == rate) return true;
    if (s_mic_rate) esp_codec_dev_close(s_mic->codec_dev);
    s_mic_rate = 0;
    esp_codec_dev_sample_info_t f = {.sample_rate = rate, .channel = MIC_CH, .bits_per_sample = 16,
                                     .channel_mask = 0x0F, .mclk_multiple = 256};
    if (esp_codec_dev_open(s_mic->codec_dev, &f) != ESP_CODEC_DEV_OK) return false;
    esp_codec_dev_set_in_gain(s_mic->codec_dev, 30.0);
    s_mic_rate = rate;
    return true;
}

static bool build_afe(int wake) {   // wake = index in VOICE_WAKE, -1 = no wake word (tap only)
    s_ready = false;
    vTaskDelay(pdMS_TO_TICKS(50));   // let the feed task leave feed()
    if (s_afe_data) { s_afe->destroy(s_afe_data); s_afe_data = NULL; }
    afe_config_t *cfg = afe_config_init(AFE_FORMAT, s_models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (!cfg) return false;
    cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    cfg->afe_perferred_core = 1;
    cfg->vad_init = true;
    cfg->wakenet_init = wake >= 0;
    if (wake >= 0) {
        const char *m = VOICE_WAKE[wake].model, *key = strchr(m, '_') ? strchr(m, '_') + 1 : m;
        char *name = esp_srmodel_filter(s_models, ESP_WN_PREFIX, key);
        if (!name) {
            set_note("Wake word \"%s\" is not in this firmware: tap the microphone", VOICE_WAKE[wake].name);
            cfg->wakenet_init = false;
        } else cfg->wakenet_model_name = name;
    }
    s_afe = esp_afe_handle_from_config(cfg);
    s_afe_data = s_afe ? s_afe->create_from_config(cfg) : NULL;
    s_wn_on = cfg->wakenet_init;
    afe_config_free(cfg);
    if (!s_afe_data) return false;
    s_built_wake = wake;
    s_ready = true;
    return true;
}

static bool build_mn(void) {
    char *name = esp_srmodel_filter(s_models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
    if (!name) return false;
    s_mn = esp_mn_handle_from_name(name);
    s_mn_data = s_mn ? s_mn->create(name, LISTEN_MS) : NULL;
    if (!s_mn_data) return false;
    esp_mn_commands_alloc(s_mn, s_mn_data);
    esp_mn_commands_clear();
    for (int i = 0; i < VOICE_CMDS_N; i++) esp_mn_commands_add(i, VOICE_CMDS[i].phrase);
    esp_mn_error_t *err = esp_mn_commands_update();
    if (err) ESP_LOGW(TAG, "%d phrases not accepted by MultiNet", err->num);
    ESP_LOGI(TAG, "MultiNet %s, %d commands", name, VOICE_CMDS_N);
    return true;
}

static void feed_task(void *arg) {
    (void)arg;
    int16_t *raw = NULL, *out = NULL;
    int chunk = 0;
    for (;;) {
        if (!s_ready) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }
        if (!out) {
            chunk = s_afe->get_feed_chunksize(s_afe_data);   // samples per channel
            out = heap_caps_malloc(chunk * MIC_CH * 2, MALLOC_CAP_SPIRAM);
            raw = heap_caps_malloc(chunk * MIC_CH * 2 * 3, MALLOC_CAP_SPIRAM);
        }
        int rate = sound_rate(), dec = rate % 16000 ? 0 : rate / 16000;
        if (!dec || dec > 3 || !mic_open(rate)) {   // 44.1 kHz playback: the bus cannot give 16 kHz now
            s_level = 0;
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (esp_codec_dev_read(s_mic->codec_dev, raw, chunk * dec * MIC_CH * 2) != ESP_CODEC_DEV_OK) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        for (int i = 0; i < chunk; i++)   // 48 kHz -> 16 kHz: average of 3 (speech is below 4 kHz)
            for (int c = 0; c < MIC_CH; c++) {
                int sum = 0;
                for (int k = 0; k < dec; k++) sum += raw[(i * dec + k) * MIC_CH + c];
                out[i * MIC_CH + c] = (int16_t)(sum / dec);
            }
        if (s_ready) s_afe->feed(s_afe_data, out);
    }
}

static void listen_begin(void) {
    s_mn->clean(s_mn_data);
    s_rec_n = 0;
    set_note("", NULL);
    xSemaphoreTake(s_mx, portMAX_DELAY);
    s_heard[0] = 0;
    xSemaphoreGive(s_mx);
    s_state = VOICE_LISTEN;
    sound_play(0);   // a click: speak now
}

static void listen_end(void) {
    if (s_wn_on) s_afe->enable_wakenet(s_afe_data);
    if (s_state == VOICE_LISTEN) s_state = VOICE_IDLE;
}

static void detect_task(void *arg) {
    (void)arg;
    int speech_ms = 0, quiet_ms = 0;
    for (;;) {
        const settings_t *st = svc_settings();
        int want = st->voice_wake >= 0 && st->voice_wake < VOICE_WAKE_N ? st->voice_wake : -1;
        if (want != s_built_wake && s_state == VOICE_IDLE) {   // wake word changed in Settings
            if (!build_afe(want)) { s_state = VOICE_OFF; set_note("Audio front end failed", NULL); vTaskDelay(pdMS_TO_TICKS(5000)); continue; }
        }
        afe_fetch_result_t *r = s_afe->fetch(s_afe_data);
        if (!r || r->ret_value == ESP_FAIL) continue;
        int ms = r->data_size / 2 / 16;   // 16 samples per ms
        int lvl = (int)((r->data_volume + 60.0f) * 100 / 60);
        s_level = lvl < 0 ? 0 : lvl > 100 ? 100 : lvl;
        if (s_state == VOICE_IDLE) {
            if (r->wakeup_state == WAKENET_DETECTED || s_tap) {
                if (s_tap && s_wn_on) s_afe->disable_wakenet(s_afe_data);
                s_tap = false;
                speech_ms = quiet_ms = 0;
                listen_begin();
            }
            continue;
        }
        if (s_state != VOICE_LISTEN) continue;
        bool google = google_ready();
        if (google && s_rec) {   // keep the sound of the phrase for Google
            int room = REC_MAX_S * 16000 - s_rec_n, n = r->data_size / 2;
            if (n > room) n = room;
            memcpy(s_rec + s_rec_n, r->data, n * 2);
            s_rec_n += n;
        }
        if (r->vad_state == VAD_SPEECH) { speech_ms += ms; quiet_ms = 0; }
        else quiet_ms += ms;
        bool done_talking = (speech_ms > 300 && quiet_ms > 700) || s_rec_n >= REC_MAX_S * 16000;
        if (st->voice_engine == SPEECH_GOOGLE) {   // no offline list: wait for the end of the phrase
            if (done_talking || speech_ms + quiet_ms > LISTEN_MS + 2000) {
                listen_end();
                if (!google) { set_note("Google only needs a key and internet", NULL); continue; }
                if (speech_ms < 300) { set_note("I heard nothing", NULL); continue; }
                s_state = VOICE_THINK;
                xTaskCreatePinnedToCore(google_task, "google", 8192, NULL, 3, NULL, 0);
            }
            continue;
        }
        esp_mn_state_t mn = s_mn->detect(s_mn_data, r->data);
        if (mn == ESP_MN_STATE_DETECTED) {
            esp_mn_results_t *res = s_mn->get_results(s_mn_data);
            int id = res->num > 0 ? res->command_id[0] : -1;
            ESP_LOGI(TAG, "command %d (%.2f): %s", id, res->num > 0 ? res->prob[0] : 0, id >= 0 && id < VOICE_CMDS_N ? VOICE_CMDS[id].phrase : "?");
            listen_end();
            if (id >= 0 && id < VOICE_CMDS_N) deliver(VOICE_CMDS[id].phrase);
            continue;
        }
        if (mn == ESP_MN_STATE_TIMEOUT || (google && done_talking && speech_ms > 600)) {
            listen_end();
            if (google && speech_ms > 300) {   // not in the list: ask Google
                s_state = VOICE_THINK;
                xTaskCreatePinnedToCore(google_task, "google", 8192, NULL, 3, NULL, 0);
            } else set_note(speech_ms > 300 ? "Not in the command list (see What can I say)" : "I heard nothing", NULL);
        }
    }
}

void voice_start(void) {
    s_mx = xSemaphoreCreateMutex();
    if (!svc_settings()->voice_on) { set_note("Voice is switched off", NULL); return; }
    if (esp_board_manager_init_device_by_name("audio_adc") != ESP_OK ||
        esp_board_manager_get_device_handle("audio_adc", (void **)&s_mic) != ESP_OK || !s_mic) {
        set_note("No microphone (audio_adc)", NULL);
        return;
    }
    s_models = esp_srmodel_init("model");
    if (!s_models) { set_note("No speech models (flash the model partition)", NULL); return; }
    s_rec = heap_caps_malloc(REC_MAX_S * 16000 * 2, MALLOC_CAP_SPIRAM);
    int wake = svc_settings()->voice_wake;
    if (!build_afe(wake >= 0 && wake < VOICE_WAKE_N ? wake : -1) || !build_mn()) {
        set_note("Speech recognition failed to start", NULL);
        return;
    }
    s_state = VOICE_IDLE;
    xTaskCreatePinnedToCore(feed_task, "sr_feed", 4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(detect_task, "sr_detect", 8192, NULL, 5, NULL, 1);
    ESP_LOGI(TAG, "listening (wake word %s)", wake >= 0 && wake < VOICE_WAKE_N ? VOICE_WAKE[wake].name : "off, tap only");
}

#else   // ESP-SR or the codec driver not in this build: no microphone, the screen says so
void voice_start(void) {
    s_mx = xSemaphoreCreateMutex();
    set_note("Speech recognition is not in this build (esp-sr)", NULL);
}
#endif
