// svc.h on the JC1060F570C: settings in NVS, clock from NTP, data from the background modules.
#include <string.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>
#include "core.h"
#include "device.h"
#include "display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "sdkconfig.h"
#include "soc/soc_caps.h"
#if SOC_TEMP_SENSOR_SUPPORTED
#include "driver/temperature_sensor.h"
#endif

static const char *TAG = "svc";
static settings_t s_set;

int64_t svc_now(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec;
}

bool svc_time_valid(void) { return svc_now() > 1767225600;  /* after 2026-01-01 */ }

// No internet for NTP: the owner sets the clock on the screen. Kept only while powered (no RTC battery).
void svc_set_time(int64_t utc) {
    struct timeval tv = {.tv_sec = (time_t)utc};
    settimeofday(&tv, NULL);
}

// ---------- settings ----------
#define SET_VERSION 10  // bump when settings_t changes (old blobs are then ignored)

static void defaults(void) {
    memset(&s_set, 0, sizeof s_set);
    s_set.setup_done = false;   // the wizard runs on the first start
    s_set.country = COUNTRY_MY;
    strlcpy(s_set.city, CONFIG_HOMEDECK_CITY, sizeof s_set.city);
    s_set.lat = atof(CONFIG_HOMEDECK_LAT);
    s_set.lon = atof(CONFIG_HOMEDECK_LON);
    s_set.tz_min = CONFIG_HOMEDECK_TZ_MIN;
    for (int i = 0; i < CITY_N; i++)   // a known city: its country, state and prayer method
        if (!strcmp(CITIES[i].name, s_set.city)) { apply_city(i); break; }
    if (!s_set.fajr_deg10) apply_method(s_set.country == COUNTRY_ID ? 1 : 0);
    s_set.asr_factor = 1;
    for (int i = 0; i < 6; i++) s_set.adhan[i] = i != 1;
    s_set.brightness = 80;
    s_set.h24 = true;
    s_set.night_auto = true;
    s_set.quran_vol = 60;
    s_set.quran_next = true;
    s_set.azan_vol = 70;
    s_set.azan_subuh_vol = 35;
    s_set.azan_pre_min = 10;
    s_set.voice_on = true;
    s_set.voice_wake = 0;                 // "Hi ESP"
    s_set.lang = LANG_EN;
    s_set.screen_dir = -1;
    s_set.voice_engine = SPEECH_OFFLINE;  // nothing leaves the house until a Google key is set
    s_set.aq_alert = 150;
    s_set.phone_access = true;
    strlcpy(s_set.wifi_ssid, CONFIG_HOMEDECK_WIFI_SSID, sizeof s_set.wifi_ssid);
    strlcpy(s_set.ha_url, CONFIG_HOMEDECK_HA_URL, sizeof s_set.ha_url);
    strlcpy(s_set.ha_token, CONFIG_HOMEDECK_HA_TOKEN, sizeof s_set.ha_token);
    strlcpy(s_set.watch, CONFIG_HOMEDECK_WATCH, sizeof s_set.watch);
    char fam[] = CONFIG_HOMEDECK_FAMILY, *save = NULL;
    int k = 0;
    for (char *t = strtok_r(fam, ";", &save); t && k < 4; t = strtok_r(NULL, ";", &save)) strlcpy(s_set.family[k++], t, 16);
}

static void apply_tz(void) {   // the C library follows the city's offset (the screens use tz_min directly)
    static int last = -99999;
    if (s_set.tz_min == last) return;
    last = s_set.tz_min;
    char tz[24];
    int m = s_set.tz_min < 0 ? -s_set.tz_min : s_set.tz_min;
    snprintf(tz, sizeof tz, "UTC%c%d:%02d", s_set.tz_min >= 0 ? '-' : '+', m / 60, m % 60);   // POSIX sign is reversed
    setenv("TZ", tz, 1);
    tzset();
}

void svc_settings_load(void) {
    defaults();
    nvs_handle_t h;
    if (nvs_open("homedeck", NVS_READONLY, &h) != ESP_OK) return;
    uint8_t ver = 0;
    size_t len = sizeof s_set;
    settings_t tmp;
    if (nvs_get_u8(h, "ver", &ver) == ESP_OK && ver == SET_VERSION &&
        nvs_get_blob(h, "set", &tmp, &len) == ESP_OK && len == sizeof tmp)
        s_set = tmp;
    nvs_close(h);
}

settings_t *svc_settings(void) { return &s_set; }

void svc_settings_save(void) {
    display_set_brightness(s_set.brightness);
    apply_tz();
    nvs_handle_t h;
    if (nvs_open("homedeck", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "ver", SET_VERSION);
    nvs_set_blob(h, "set", &s_set, sizeof s_set);
    nvs_commit(h);
    nvs_close(h);
}

// ---------- status ----------
#if SOC_TEMP_SENSOR_SUPPORTED
static temperature_sensor_handle_t s_temp;
#endif

void svc_netstat(netstat_t *o) {
    memset(o, 0, sizeof *o);
    o->wifi_up = net_wifi_up();
    net_ap_info(o);
    o->rssi = net_rssi();
    net_ip(o->ip);
    o->uptime_s = (uint32_t)(esp_timer_get_time() / 1000000);
    o->heap_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    o->psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    o->psram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
#if SOC_TEMP_SENSOR_SUPPORTED
    if (!s_temp) {
        temperature_sensor_config_t c = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
        if (temperature_sensor_install(&c, &s_temp) == ESP_OK) temperature_sensor_enable(s_temp);
    }
    if (s_temp) temperature_sensor_get_celsius(s_temp, &o->cpu_temp);
#endif
}

// ---------- data from the background modules (copied, so the UI never sees a half update) ----------
static weather_t s_wx;
const weather_t *svc_weather(void) {
    net_copy_weather(&s_wx);
    return &s_wx;
}
static air_t s_air;
const air_t *svc_air(void) {
    net_copy_air(&s_air);
    return &s_air;
}
int svc_home_list(hdev_t *out, int max) { return net_copy_home(out, max); }
void svc_home_toggle(const char *id) { net_home_command(id, "toggle", 0); }
void svc_home_set(const char *id, int v) { net_home_command(id, "set", v); }
int svc_tennis_today(tmatch_t *out, int max, int64_t *updated) { return net_copy_tennis(out, max, updated); }
void svc_beep(int kind) { sound_play(kind); }

// Markets need a data source chosen by the owner (quote APIs): not wired yet, the app shows its empty state.
int svc_quotes(quote_t *out, int max) { (void)out; (void)max; return 0; }

// Photo frame (photo.c), Family board (family.c), Quran (quran.c) implement their svc_* functions there.

// Azan player: WAV files on the SD card, played by sound.c
int svc_azan_files(char names[][32], int max) { return sound_azan_list(names, max); }
void svc_azan_play(int file, int volume) { sound_play_azan(file, volume); }
int svc_azan_progress(void) { return sound_progress(); }

// Network watch: checked by net_fetch.c
int svc_watch(watch_t *out, int max) { return net_copy_watch(out, max); }

// Zigbee / Thread: the screen is ready, the radio stack is not in this build yet. Next step: Espressif's
// esp-zigbee-sdk (coordinator) or OpenThread border router, once they list the esp32s31 target.
int svc_mesh_list(mesh_dev_t *out, int max) { (void)out; (void)max; return 0; }
void svc_mesh_info(mesh_info_t *o) {
    memset(o, 0, sizeof *o);
    strlcpy(o->thread_name, "-", sizeof o->thread_name);
    strlcpy(o->role, "not built", sizeof o->role);
}
void svc_mesh_permit_join(int seconds) { (void)seconds; }
void svc_mesh_toggle(int index) { (void)index; }

// Voice: svc_voice, svc_voice_start and svc_voice_take are in voice.c (ESP-SR + Google Speech).

void svc_init(void) {
    svc_settings_load();
    apply_tz();
    ESP_LOGI(TAG, "settings: %s %.4f,%.4f tz %+d min", s_set.city, s_set.lat, s_set.lon, s_set.tz_min);
}
