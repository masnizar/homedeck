// HomeDeck — the data the UI reads and the actions it asks for.
// One implementation per platform: sim/svc_sim.c (sample data, PC + browser) and
// firmware/main/svc_device.c (Wi-Fi, NTP, Open-Meteo, NVS, audio on the JC1060F570C).
// Every function is called from the LVGL thread only and must return quickly.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---------- time ----------
int64_t svc_now(void);              // seconds since 1970-01-01 UTC
bool svc_time_valid(void);          // false until NTP (or the RTC) gave a real time

// ---------- settings (kept in NVS on the device, all editable on the screen) ----------
enum { COUNTRY_MY, COUNTRY_ID, COUNTRY_N };
// One alarm: a fixed time, or minutes before/after a prayer time (e.g. 30 min before Subuh).
enum { ALARM_CHIME, ALARM_AZAN, ALARM_SOUNDS };
#define ALARM_N 6
typedef struct {
    bool on;
    uint8_t days;                   // bit 0 = Sunday .. bit 6 = Saturday; 0 = once (switches itself off)
    int8_t prayer;                  // -1 = fixed time, else PR_FAJR..PR_ISHA
    int16_t min;                    // fixed: minutes after midnight
    int16_t offset;                 // prayer: minutes added (-90..+90)
    uint8_t sound;                  // ALARM_*
    char label[16];
} alarm_t;
enum { SPEECH_OFFLINE, SPEECH_BOTH, SPEECH_GOOGLE };   // where speech becomes text
typedef struct {
    bool setup_done;                // false: the first-start wizard opens
    int country;                    // COUNTRY_*: public holidays, prayer method default, city list
    int state;                      // Malaysia: index in MY_STATE (state holidays, weekend); -1 = none
    char city[32];
    double lat, lon;
    int tz_min;                     // minutes east of UTC (Malaysia 480, WIB 420, WITA 480, WIT 540)
    int prayer_method;              // index in PRAYER_METHOD (core.h)
    int fajr_deg10, isha_deg10;     // sun angles x10, set by the method
    int asr_factor;                 // 1 Shafi'i, 2 Hanafi
    int ihtiyat_min;                // safety minutes added to every time
    int hijri_adj;                  // days added to the tabular Hijri date (-2..+2)
    int screen_dir;                 // compass heading (0..359) of someone facing the screen, -1 = not set:
                                    // the qibla compass then points the real way in the room
    bool adhan[6];                  // sound per prayer (Fajr..Isha, sunrise ignored)
    int brightness;                 // 5..100 %
    bool h24;                       // 24-hour clock
    bool night_auto;                // night clock between Isha + 1 h and Fajr
    int night_face, night_color;    // stand-by clock face and colour (swipe on the night clock)
    bool idle_photos;               // idle screen = Photo frame instead of Today
    int azan_file, azan_vol, azan_subuh_vol;   // chosen WAV, volume %, Subuh volume %
    int azan_pre_min;               // reminder chime this many minutes before (0 = off)
    int quran_reciter, quran_vol;
    bool quran_next;                // play the next surah when one ends
    bool voice_on;
    int voice_wake;                 // index in VOICE_WAKE (offline wake words), -1 = tap the microphone only
    int voice_engine;               // SPEECH_*: offline commands, then Google for anything else, or Google only
    char google_key[64];            // Google Cloud Speech-to-Text API key ("" = not set)
    int lang;                       // LANG_EN, LANG_ID: screen language (offline voice commands stay English)
    int aq_alert;                   // haze alert from this US AQI on (0 = off)
    bool phone_access;              // web page for phones on the home network / hotspot
    char wifi_ssid[33];             // the password stays in the Wi-Fi driver's own storage
    char ha_url[96], ha_token[200]; // Home Assistant (empty = not used)
    char watch[200];                // network watch: "Name=host:port;..."
    char family[4][16];             // family board members
    alarm_t alarm[ALARM_N];
    char school[3][12];             // school holidays, up to 3 schools: ids from schools.json, "own" = own list, "" = empty
} settings_t;

settings_t *svc_settings(void);
void svc_settings_save(void);      // persist; device also applies brightness

// ---------- network ----------
typedef struct {
    bool wifi_up, eth_up;
    int rssi;                       // dBm
    char ip[16];
    bool ap_on;                     // own hotspot for phones (no home Wi-Fi yet, or switched on)
    char ap_ssid[24], ap_pass[16], ap_ip[16];
    uint32_t uptime_s;
    uint32_t heap_free, psram_free, psram_total;
    float cpu_temp;
} netstat_t;
void svc_netstat(netstat_t *out);
typedef struct { char ssid[33]; int rssi; bool secure; } wifi_ap_t;
enum { WIFI_NONE, WIFI_CONNECTING, WIFI_CONNECTED, WIFI_FAILED };
int svc_wifi_scan(wifi_ap_t *out, int max);          // last scan (a new one starts in the background); out NULL = count only
void svc_wifi_connect(const char *ssid, const char *password);   // also saves them
int svc_wifi_state(void);
void svc_hotspot(bool on);
void svc_set_time(int64_t utc);                      // when there is no internet for NTP

// ---------- weather (Open-Meteo, no key) ----------
typedef struct {
    bool valid;
    int64_t updated;                // UTC seconds
    float temp, feels, wind_kmh;
    int humidity, code;             // WMO weather code
    float uv;
    float hourly_temp[24];          // from the current hour on
    int hourly_rain[24];            // precipitation probability %
    int hourly_code[24];
    int day_code[7];
    float day_hi[7], day_lo[7];
    int day_rain[7];
    int sunrise_min, sunset_min;    // local minutes after midnight, today
} weather_t;
const weather_t *svc_weather(void);

// ---------- air quality (Open-Meteo air-quality API, no key) ----------
typedef struct {
    bool valid;
    int64_t updated;
    int aqi;                        // US AQI now
    float pm25, pm10, o3, no2;      // ug/m3
    int hourly_aqi[24];             // from this hour on
    float hourly_pm25[24];
    int day_max_aqi[4];             // today + 3 days
} air_t;
const air_t *svc_air(void);

// ---------- public holidays: years the built-in table does not have, downloaded by the device ----------
struct holiday;
int svc_holidays_extra(const struct holiday **out);
const char *svc_school_text(void);                  // the family's own school dates (phone page), one per line

// ---------- home control (Home Assistant REST API) ----------
enum { DEV_LIGHT, DEV_FAN, DEV_AC, DEV_PLUG, DEV_LOCK, DEV_BLIND, DEV_SCENE, DEV_SENSOR };
typedef struct {
    char id[40], name[24], room[16];
    int kind;
    bool on;
    int value;                      // brightness %, AC setpoint, blind %, sensor value x10
} hdev_t;
int svc_home_list(hdev_t *out, int max);
void svc_home_toggle(const char *id);
void svc_home_set(const char *id, int value);

// ---------- tennis today (ATP + WTA results and schedule from ESPN's public scoreboard) ----------
enum { TM_SCHEDULED, TM_LIVE, TM_FINAL };
typedef struct {
    char tour[4];                   // "ATP" / "WTA"
    char event[32], round[24], court[20];
    char name[2][32];               // player, or "A. One / B. Two" in doubles
    int seed[2];                    // 0 = none
    int sets[2][5];                 // games per set, -1 = not played
    int state;                      // TM_*
    int winner;                     // -1, 0, 1
    int64_t start;                  // UTC seconds
} tmatch_t;
int svc_tennis_today(tmatch_t *out, int max, int64_t *updated);   // updated: UTC of the last fetch, 0 = never

// ---------- markets ----------
typedef struct {
    char sym[12], name[24], unit[8];
    float price, change_pct;
    float hist[30];                 // last 30 days, oldest first
} quote_t;
int svc_quotes(quote_t *out, int max);

// ---------- Zigbee / Thread hub (the S31's 802.15.4 radio) ----------
enum { MESH_TEMP, MESH_DOOR, MESH_MOTION, MESH_BUTTON, MESH_BULB, MESH_PLUG, MESH_LEAK };
typedef struct {
    char name[24], room[16];
    int kind;
    bool thread;                    // false = Zigbee, true = Thread (Matter)
    bool online;
    int battery;                    // %, -1 = mains powered
    int value;                      // temp x10, 1/0 open/closed or motion/clear, bulb %, plug W
    int lqi;                        // link quality 0..255
    uint32_t seen_s;                // seconds since last message
} mesh_dev_t;
typedef struct {
    bool zigbee_up, thread_up;
    int channel;
    uint16_t pan_id;
    char thread_name[20];
    char role[12];                  // "Coordinator", "Leader", ...
    int join_left_s;                // > 0 while pairing is open
} mesh_info_t;
int svc_mesh_list(mesh_dev_t *out, int max);
void svc_mesh_info(mesh_info_t *out);
void svc_mesh_permit_join(int seconds);
void svc_mesh_toggle(int index);

// ---------- voice commands (2 microphones on the ES8389) ----------
enum { VOICE_OFF, VOICE_IDLE, VOICE_LISTEN, VOICE_THINK, VOICE_SPEAK };
typedef struct {
    int state;
    int level;                      // microphone level 0..100 while listening
    char heard[96];                 // the last thing understood ("" while listening)
    char note[80];                  // why nothing was understood / what is wrong ("" = fine)
} voice_t;
void svc_voice(voice_t *out);
void svc_voice_start(void);         // like saying the wake word
bool svc_voice_take(char *text, int max);  // a finished phrase for the UI to answer, once

// ---------- azan player (WAV files on the SD card, /sdcard/azan) ----------
int svc_azan_files(char names[][32], int max);
void svc_azan_play(int file, int volume);   // file -1 = stop
int svc_azan_progress(void);                // 0..100 while playing, -1 = not playing

// ---------- server and network watch ----------
typedef struct {
    char name[24], host[40];
    int port;
    char path[40];                  // HTTP check: "/sap/public/ping" ("" = TCP connect only)
    int code;                       // last HTTP status (0 = none / TCP check)
    bool up;
    int ms;                         // last answer time, -1 = no answer
    int hist[30];                   // last 30 checks, ms (-1 = failed), oldest first
    int64_t since;                  // UTC when the state last changed
} watch_t;
int svc_watch(watch_t *out, int max);
// settings.watch entries ("Name=...;Name=..."): host:port = TCP connect, http://host[:port]/path = the page must
// answer 2xx/3xx (SAP: /sap/public/ping), https://host[:port] = TCP connect to that port (443) since self-signed
// certificates (ESXi, SAP) cannot be checked. Fills name/host/port/path; returns false when the entry is not valid.
bool watch_parse(const char *entry, watch_t *w);

// ---------- internet speed test (speed.cloudflare.com: ping, then download, then upload, ~20 s) ----------
enum { SPEED_IDLE, SPEED_PING, SPEED_DOWN, SPEED_UP, SPEED_DONE, SPEED_FAIL };
enum { SPEED_ERR_NONE, SPEED_ERR_WIFI, SPEED_ERR_SERVER, SPEED_ERR_BROKEN };
#define SPEED_HIST 6
typedef struct {
    int64_t when;                   // UTC when it ran
    float ping_ms, jitter_ms;
    float down_mbps, up_mbps;       // megabits per second
} speed_result_t;
typedef struct {
    int state;                      // SPEED_*
    int err;                        // SPEED_ERR_* when state is SPEED_FAIL
    int pct;                        // progress of the whole test, 0..100
    float now_mbps;                 // live speed of the phase that runs (download or upload)
    speed_result_t cur;             // the test that runs (or ran): values appear as phases finish
    char server[24];                // Cloudflare data centre that answered, such as "KUL"
    speed_result_t hist[SPEED_HIST];   // finished tests, newest first (kept after a restart)
    int nhist;
} speed_t;
void svc_speed(speed_t *out);
void svc_speed_start(void);         // ignored while a test runs

// ---------- photo frame (SD card /sdcard/photos and pictures picked in Google Photos) ----------
typedef struct {
    int count;                      // photos ready to show
    int sd_count, google_count;
    int google_state;               // 0 not set up, 1 sign in (show code), 2 pick photos (show link), 3 linked, 4 downloading
    char google_url[160];           // what the QR code opens
    char google_code[16];           // device sign-in code (state 1)
    int64_t synced;                 // UTC of the last Google download
} photo_info_t;
void svc_photo_info(photo_info_t *out);
// The photo as RGB565 (w x h), ready for the screen; false while it is still loading (ask again later).
// The pixels of the last two photos asked for stay valid (the frame cross-fades between them).
bool svc_photo(int index, const uint16_t **px, int *w, int *h, char *caption, int cap_max);
void svc_photo_google_start(void);  // begin (or redo) linking Google Photos

// ---------- family board ----------
enum { FAM_NOTE, FAM_CHORE, FAM_SHOP };
typedef struct {
    int kind;
    char text[64];
    int who;                        // member index, -1 = everyone
    bool done;
    int64_t when;                   // UTC when written
} fam_item_t;
int svc_family_members(char names[][16], uint32_t *colors, int max);
int svc_family(fam_item_t *out, int max);
void svc_family_toggle(int index);  // index into svc_family's list
void svc_family_add(int kind, const char *text, int who);
void svc_family_clear(int kind);    // remove the done items of one kind (notes: all)

// ---------- Quran player (streamed from cdn.mp3quran.net, or /sdcard/quran/NNN.mp3) ----------
typedef struct { const char *name, *meaning; int ayahs; int meccan; } surah_t;
extern const surah_t SURAH[114];
typedef struct {
    int surah;                      // 1..114, 0 = nothing
    bool playing, loading;
    int pos_s, len_s;               // position and length, seconds (len 0 = unknown yet)
    int sleep_left_s;               // stop timer, 0 = off
    bool offline;                   // playing from the SD card
    char err[48];
} quran_t;
extern const char *const RECITER[];
extern const int RECITER_N;
void svc_quran(quran_t *out);
void svc_quran_play(int surah);     // 0 = stop
void svc_quran_pause(bool pause);
void svc_quran_sleep(int minutes);  // 0 = off

// ---------- sound ----------
void svc_beep(int kind);            // 0 click, 1 timer done, 2 adhan reminder

#ifdef __cplusplus
}
#endif
