// HomeDeck PC simulator.
//   homedeck_sim.exe                              window 1024x600, mouse = finger, real clock
//   homedeck_sim.exe --time 2026-12-12T19:55 --speed 60     start at a given local time, 60x faster
//   homedeck_sim.exe --app prayer                 open one app first
//   homedeck_sim.exe --shots DIR [--time ...] [--lang id]     no window: render every app to DIR/<id>.bmp
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "lvgl.h"
#include "ui.h"

#ifdef HOMEDECK_SDL
#include <SDL2/SDL.h>
#endif

extern int64_t sim_utc;
extern uint32_t sim_ms;

static uint32_t s_ms;
static uint32_t tick_cb(void) { return s_ms; }

static int64_t parse_local(const char *s, int tz_min) {
    int y, mo, d, h = 0, mi = 0, se = 0;
    if (sscanf(s, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) < 3) return -1;
    return (days_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se) - (int64_t)tz_min * 60;
}

static const app_t *find_app(const char *id) {
    if (!strcmp(id, "apps")) return &APP_APPS;
    if (!strcmp(id, "setup")) return &APP_SETUP;
    for (int i = 0; i < APP_COUNT; i++)
        if (!strcmp(APPS[i]->id, id)) return APPS[i];
    return NULL;
}

// ---------- headless screenshots ----------
static uint16_t *s_fb;
static void flush_mem(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++)
        memcpy(&s_fb[y * SCR_W + a->x1], px + (size_t)(y - a->y1) * w * 2, (size_t)w * 2);
    lv_display_flush_ready(d);
}

static void write_bmp(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    int row = SCR_W * 3, size = 54 + row * SCR_H;
    uint8_t h[54] = {'B', 'M'};
    memcpy(h + 2, &size, 4);
    h[10] = 54; h[14] = 40;
    int w = SCR_W, hh = -SCR_H;
    memcpy(h + 18, &w, 4);
    memcpy(h + 22, &hh, 4);
    h[26] = 1; h[28] = 24;
    fwrite(h, 1, 54, f);
    uint8_t *line = malloc(row);
    for (int y = 0; y < SCR_H; y++) {
        for (int x = 0; x < SCR_W; x++) {
            uint16_t c = s_fb[y * SCR_W + x];
            line[x * 3 + 2] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            line[x * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            line[x * 3 + 0] = (uint8_t)((c & 31) * 255 / 31);
        }
        fwrite(line, 1, row, f);
    }
    free(line);
    fclose(f);
}

static void settle(lv_display_t *d, int ms) {
    for (int i = 0; i < ms / 50; i++) {
        s_ms += 50;
        sim_ms = s_ms;
        lv_timer_handler();
    }
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(d);
}

static void kb_dummy(const char *t, void *u) { (void)t; (void)u; }

static void snap(lv_display_t *d, const char *dir, const char *name, int ms) {
    char path[512];
    settle(d, ms);
    snprintf(path, sizeof path, "%s/%s.bmp", dir, name);
    write_bmp(path);
    printf("%s\n", path);
}

static int shots(const char *dir, int64_t start) {
    sim_utc = start;
    s_fb = calloc(SCR_W * SCR_H, 2);
    lv_display_t *d = lv_display_create(SCR_W, SCR_H);
    size_t bytes = SCR_W * SCR_H * 2;
    lv_display_set_buffers(d, malloc(bytes), NULL, bytes, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d, flush_mem);
    ui_start();
    char path[512];
    for (int i = -1; i < APP_COUNT; i++) {
        const app_t *a = i < 0 ? &APP_APPS : APPS[i];
        if (a == &APP_QURAN) svc_quran_play(18);   // something playing, 10 minutes in
        ui_open(a);
        settle(d, a == &APP_QURAN ? 2000 : 600);
        if (a == &APP_VOICE)  // two phrases, so the conversation is not empty
            for (int k = 0; k < 2; k++) {
                svc_voice_start();
                settle(d, 3300);
            }
        snprintf(path, sizeof path, "%s/%s.bmp", dir, a->id);
        write_bmp(path);
        printf("%s\n", path);
        if (a == &APP_PHOTO) {   // the Google Photos linking panel
            svc_photo_google_start();
            photo_show_sources();
            settle(d, 600);
            snprintf(path, sizeof path, "%s/photos-sources.bmp", dir);
            write_bmp(path);
            printf("%s\n", path);
        }
        if (a == &APP_FAMILY) {   // the on-screen keyboard
            char kt[80];   // same title as app_family.c builds
            snprintf(kt, sizeof kt, T("%s  \xC2\xB7  from %s"), T("New note"), "Ibu");
            ui_keyboard(kt, kb_dummy, NULL);
            settle(d, 300);
            snprintf(path, sizeof path, "%s/family-keyboard.bmp", dir);
            write_bmp(path);
            printf("%s\n", path);
            lv_obj_clean(lv_layer_top());
        }
        if (a == &APP_NIGHT) {   // the other stand-by faces
            static const char *F[] = {"night-analog", "night-split", "night-ring", "night-words", "night-bold"};
            for (int k = 0; k < 5; k++) { night_next_face(); snap(d, dir, F[k], 300); }
            svc_settings()->night_color = 4;   // Bold in blue, then back to big digits in red
            for (int k = 0; k < 6; k++) night_next_face();   /* a full round: rebuilt in the new colour */
            snap(d, dir, "night-bold-blue", 300);
            svc_settings()->night_color = 0;
            night_next_face();
        }
        if (a == &APP_SET) {   // every settings section
            static const char *S[] = {"settings-wifi", "settings-location", "settings-prayer", "settings-display",
                                      "settings-smarthome", "settings-family", "settings-about"};
            for (int k = 0; k < 7; k++) { settings_open_section(k); snap(d, dir, S[k], 300); }
            settings_open_section(5);
            settings_school_picker();
            snap(d, dir, "settings-school", 300);
            lv_obj_clean(lv_layer_top());
        }
        if (a == &APP_CLOCK) {   // alarms: the list, one alarm, and one ringing
            alarm_panel(-1);
            snap(d, dir, "clock-alarms", 300);
            lv_obj_clean(lv_layer_top());
            alarm_panel(1);
            snap(d, dir, "clock-alarm-edit", 300);
            lv_obj_clean(lv_layer_top());
            alarm_ring_now(0);
            snap(d, dir, "clock-alarm-ring", 300);
            alarm_stop();
            svc_settings()->alarm[0].on = true;
        }
        if (a == &APP_PRAY) {   // Ramadan, before sahur ends: the Imsak row and its countdown
            int64_t keep = sim_utc;
            sim_utc = parse_local("2027-02-20T04:40", svc_settings()->tz_min);
            ui_open(a);
            snap(d, dir, "prayer-ramadan", 600);
            sim_utc = keep;
            ui_open(a);
        }
        if (a == &APP_NET) {   // the speed test page: the last result, then a test half way
            netwatch_view(1);
            snap(d, dir, "netwatch-speed", 300);
            svc_speed_start();
            snap(d, dir, "netwatch-speed-run", 5200);
            netwatch_view(0);
        }
        if (a == &APP_VOICE) {
            voice_options(0);
            snap(d, dir, "voice-options", 300);
            voice_options(1);
            snap(d, dir, "voice-commands", 300);
            lv_obj_clean(lv_layer_top());
        }
    }
    ui_open(&APP_SETUP);   // the first-start wizard
    for (int k = 0; k < 5; k++) {
        char n[32];
        setup_show_step(k);
        snprintf(n, sizeof n, "setup-%d", k + 1);
        snap(d, dir, n, 300);
    }
    return 0;
}

int main(int argc, char **argv) {
    const char *shot_dir = NULL, *app = NULL, *at = NULL;
    int speed = 1, voice_test = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shots") && i + 1 < argc) shot_dir = argv[++i];
        else if (!strcmp(argv[i], "--time") && i + 1 < argc) at = argv[++i];
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) speed = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--app") && i + 1 < argc) app = argv[++i];
        else if (!strcmp(argv[i], "--voice-test")) voice_test = 1;
        else if (!strcmp(argv[i], "--lang") && i + 1 < argc) svc_settings()->lang = !strcmp(argv[++i], "id") ? LANG_ID : LANG_EN;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    lv_init();
    lv_tick_set_cb(tick_cb);
    int64_t start = at ? parse_local(at, svc_settings()->tz_min) : (int64_t)time(NULL);
    if (start < 0) { fprintf(stderr, "bad --time, use 2026-12-12T12:58\n"); return 2; }
    if (shot_dir) return shots(shot_dir, start);
    if (voice_test) {   // every offline command and some free phrases through voice_answer
        sim_utc = start;
        lv_display_t *d = lv_display_create(SCR_W, SCR_H);
        size_t bytes = SCR_W * SCR_H * 2;
        s_fb = calloc(SCR_W * SCR_H, 2);
        lv_display_set_buffers(d, malloc(bytes), NULL, bytes, LV_DISPLAY_RENDER_MODE_FULL);
        lv_display_set_flush_cb(d, flush_mem);
        ui_start();
        static const char *extra[] = {"kejutkan saya jam 5.30 pagi", "bangunkan jam 6", "set alarm for 7:15 pm",
            "set an alarm for two", "wake me 20 minutes before fajr", "alarm satu jam sebelum subuh", "when is my alarm",
            "timer 10 minit", "set a timer for an hour", "how much time is left", "cancel the timer", "lampu ruang tamu off",
            "bila cuti sekolah", "putar surah yasin",
            // Indonesian (Google Speech with the screen in Bahasa Indonesia)
            "bangunkan saya jam 5 pagi", "pasang alarm jam setengah enam", "alarm 30 menit sebelum subuh",
            "setel alarm jam enam lewat seperempat", "alarm jam tujuh kurang seperempat", "bangunkan saya jam sembilan malam",
            "alarm jam dua belas siang", "pasang alarm satu jam setelah isya", "alarm 20 menit lagi", "alarm saya jam berapa",
            "kapan alarm berikutnya", "matikan alarm", "tunda", "batalkan semua alarm", "jam berapa sekarang", "kapan maghrib",
            "kapan dzuhur", "jam berapa ashar", "kapan isya", "waktu sholat berikutnya", "setel timer 10 menit",
            "setel timer dua puluh lima menit", "timer setengah jam", "sisa timer berapa", "hentikan timer",
            "nyalakan lampu ruang tamu", "matikan lampu teras", "nyalakan lampu dapur", "putar surat yasin",
            "putar surat al mulk", "hentikan quran", "cuaca hari ini", "apakah akan hujan", "kualitas udara",
            "libur sekolah berikutnya", "hari libur berikutnya", "tanggal berapa hari ini",
            "tambah telur ke daftar belanja", "selamat pagi", "selamat malam"};
        int bad = 0, n = VOICE_CMDS_N + (int)(sizeof extra / sizeof extra[0]);
        const char *sorry = T("Sorry, I did not get that. Try: lights, prayer times, weather, timer, holidays, air, surah, shopping list.");
        const char *saytime = T("Say a time, for example: set alarm for six thirty.");
        for (int i = 0; i < n; i++) {
            const char *q = i < VOICE_CMDS_N ? VOICE_CMDS[i].phrase : extra[i - VOICE_CMDS_N];
            char a[320];
            voice_answer(q, a, sizeof a);
            bool fail = !strcmp(a, sorry) || !strcmp(a, saytime);   // "could not find" = understood, no such device
            bad += fail;
            printf("%s %-45s -> %s\n", fail ? "FAIL" : "ok  ", q, a);
            lv_timer_handler();
        }
        printf("%d of %d understood\n", n - bad, n);
        // alarm logic: rings in its minute, snooze rings again 9 min later, a one-time alarm switches off
        settings_t *st = svc_settings();
        memset(st->alarm, 0, sizeof st->alarm);
        int64_t t0 = (sim_utc / 60 + 2) * 60;   // a whole minute, 2 minutes ahead
        dt_t at;
        dt_local(t0, st->tz_min, &at);
        int slot = alarm_set_once(-1, at.h * 60 + at.mi);
        int ok = 0, steps = 0;
        sim_utc = t0 - 61; alarm_poll(); sim_utc = t0 - 30; alarm_poll();
        ok += !alarm_ringing(); steps++;
        sim_utc = t0 + 5; alarm_poll();
        ok += alarm_ringing(); steps++;
        alarm_snooze();
        sim_utc = t0 + 5 + 8 * 60; alarm_poll();
        ok += !alarm_ringing(); steps++;
        sim_utc = t0 + 5 + 9 * 60 + 1; alarm_poll();
        ok += alarm_ringing(); steps++;
        alarm_stop();
        ok += !st->alarm[slot].on; steps++;
        // a prayer alarm: 20 min before Subuh tomorrow rings at that minute
        memset(st->alarm, 0, sizeof st->alarm);
        st->alarm[0] = (alarm_t){true, 0x7F, PR_FAJR, 0, -20, ALARM_CHIME, "Tahajjud"};
        int64_t in = alarm_in(&st->alarm[0]);
        sim_utc += in - 30; alarm_poll(); sim_utc += 20; alarm_poll();
        ok += !alarm_ringing(); steps++;
        sim_utc += 40; alarm_poll();
        ok += alarm_ringing(); steps++;
        alarm_stop();
        ok += st->alarm[0].on; steps++;   // a repeating alarm stays on
        printf("alarm checks: %d of %d\n", ok, steps);
        bad += steps - ok;
        return bad ? 1 : 0;
    }

#ifdef HOMEDECK_SDL
    lv_display_t *d = lv_sdl_window_create(SCR_W, SCR_H);
    lv_sdl_window_set_title(d, "HomeDeck simulator - Guition JC1060F570C (ESP32-S31, 1024x600)");
    lv_sdl_mouse_create();
    lv_sdl_keyboard_create();
    sim_utc = start;
    ui_start();
    if (app && find_app(app)) ui_open(find_app(app));
    uint32_t t0 = SDL_GetTicks();
    for (;;) {
        uint32_t now = SDL_GetTicks();
        s_ms = now - t0;
        sim_ms = s_ms;
        sim_utc = start + (int64_t)s_ms * speed / 1000;
        uint32_t wait = lv_timer_handler();
        SDL_Delay(wait > 10 ? 10 : wait);
    }
#else
    (void)app; (void)speed;
    fprintf(stderr, "built without SDL: use --shots DIR\n");
    return 2;
#endif
}
