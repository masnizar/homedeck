// Internal interfaces between the device modules (not used by the UI).
#pragma once
#include <stdbool.h>
#include "svc.h"

// net_fetch.c: Wi-Fi + hotspot, NTP, weather, air quality, holidays, Home Assistant (one background task)
void net_start(void);
bool net_wifi_up(void);
int net_rssi(void);
void net_ip(char out[16]);
void net_copy_weather(weather_t *out);
void net_copy_air(air_t *out);
void net_ap_info(netstat_t *o);
int net_copy_home(hdev_t *out, int max);
void net_home_command(const char *id, const char *action, int value);   // queued, sent by the task
int net_copy_watch(watch_t *out, int max);

int net_copy_tennis(tmatch_t *out, int max, int64_t *updated);
// HTTP helpers for the other modules (photo.c): body in PSRAM, caller frees out->buf
typedef struct { char *buf; int len, cap; } body_t;
int net_http(const char *method, const char *url, const char *bearer, const char *ctype, const char *body,
             body_t *out, int cap);
int net_download(const char *url, const char *bearer, const char *path);

// schools_dl.c: school holiday list from GitHub (weekly), copy on the SD card
void schools_load_cache(void);
bool schools_fetch(void);                       // true = done (or no URL), false = try again later

// voice.c: ES8389 microphones -> ESP-SR (wake word + English commands) or Google Speech-to-Text
void voice_start(void);

// photo.c: SD card photos + Google Photos Picker, JPEG decoding into PSRAM
void photo_start(void);
void photo_rescan(void);                         // after a phone upload
// family.c: family board items in NVS + a small web page for the phones (http://<display ip>/)
void family_start(void);
// quran.c: MP3 recitation from the SD card or cdn.mp3quran.net
void quran_start(void);
void quran_interrupt(void);                      // the azan starts: pause the recitation
// sound.c: raw PCM for quran.c (one user at a time; tones and azan wait for the end)
bool sound_pcm_begin(int rate, int ch, int volume);
void sound_pcm_write(const void *pcm, int bytes);
void sound_pcm_end(void);

// sound.c: ES8389 + NS4150 speakers
void sound_init(void);
void sound_play(int kind);                       // 0 click, 1 chime, 2 reminder
void sound_play_azan(int file, int volume);      // file -1 = stop
int sound_progress(void);                        // 0..100 while a WAV plays, -1 otherwise
int sound_rate(void);                            // current I2S sample rate (playback and microphones share the bus)
int sound_azan_list(char names[][32], int max);  // /sdcard/azan/*.wav without ".wav"
