// Voice: a wake word ("Hi ESP") or a tap, then the device turns speech into text (offline English commands
// with ESP-SR, or Google Speech-to-Text), this file understands the text and answers from the same data
// the screens use (English, and Malay / Indonesian words where Google gives them).
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

#define LOG_N 6
static struct { char q[96], a[320]; } s_log[LOG_N];
static int s_nlog;
static lv_obj_t *v_ring, *v_mic, *v_state, *v_log;

static bool has(const char *t, const char *w) { return strstr(t, w) != NULL; }
static bool any(const char *t, const char *const *w) {
    for (; *w; w++)
        if (has(t, *w)) return true;
    return false;
}

// Letters only, doubled letters once, no "h" at the end of a word: "Al-Faatiha" and "al fatihah" both
// become "alfatia" / "fatia", so a surah is found however it is spelled.
static void spell(const char *in, char *out, int max) {
    int k = 0;
    for (const char *c = in; *c && k < max - 1; c++) {
        char ch = (char)tolower((unsigned char)*c);
        if (ch < 'a' || ch > 'z') continue;
        bool end = !isalpha((unsigned char)c[1]);
        if (ch == 'h' && end && k) continue;
        if (k && out[k - 1] == ch) continue;
        out[k++] = ch;
    }
    out[k] = 0;
}

// Prayer names in English, Malay and Indonesian spellings ("dzuhur" holds "zuhur", "isyak" holds "isya").
static int find_prayer(const char *t) {
    static const char *const keys[PR_N][7] = {{"subuh", "fajr", "shubuh", NULL},
                                              {"syuruk", "sunrise", "terbit", "syuruq", NULL},
                                              {"zohor", "zuhur", "dhuhr", "lohor", "zhuhur", "duhur", NULL},
                                              {"asar", "asr", "ashar", NULL},
                                              {"maghrib", "magrib", NULL},
                                              {"isya", "isha", NULL}};
    for (int i = 0; i < PR_N; i++)
        if (any(t, keys[i])) return i;
    return -1;
}


// ---------- numbers and times in a phrase: "6:30", "jam 5.30 pagi", "six forty five", "one hour" ----------
#define MAXW 24
static int words_of(const char *t, char w[MAXW][16]) {   // split on spaces and : . , -
    int n = 0, k = 0;
    for (const char *c = t;; c++) {
        bool sep = !*c || *c == ' ' || *c == ':' || *c == '.' || *c == ',' || *c == '-' || *c == '?';
        if (!sep && k < 15) w[n][k++] = *c;
        if (sep && k) { w[n][k] = 0; k = 0; if (++n == MAXW) break; }
        if (!*c) break;
    }
    return n;
}
static int word_num(const char *w) {
    static const char *const U[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven",
                                    "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    static const char *const T[] = {"twenty", "thirty", "forty", "fifty", "sixty"};
    static const char *const MY[] = {"kosong", "satu", "dua", "tiga", "empat", "lima", "enam", "tujuh", "lapan", "sembilan", "sepuluh"};
    if (isdigit((unsigned char)w[0])) return atoi(w);
    for (int i = 0; i < 20; i++) if (!strcmp(w, U[i])) return i;
    for (int i = 0; i < 5; i++) if (!strcmp(w, T[i])) return 20 + i * 10;
    for (int i = 0; i < 11; i++) if (!strcmp(w, MY[i])) return i;
    if (!strcmp(w, "delapan")) return 8;
    if (!strcmp(w, "nol")) return 0;
    if (!strcmp(w, "sebelas")) return 11;
    if (!strcmp(w, "an") || !strcmp(w, "a")) return -2;   // "an hour"
    return -1;
}
// "forty five" = 45, "25" = 25, Indonesian / Malay "dua belas" = 12, "dua puluh lima" = 25.
static int num_at(char w[MAXW][16], int n, int i, int *used) {
    int v = word_num(w[i]);
    *used = 1;
    bool word = !isdigit((unsigned char)w[i][0]);
    if (word && v > 0 && v < 10 && i + 1 < n && !strcmp(w[i + 1], "belas")) { *used = 2; return v + 10; }
    if (word && v > 0 && v < 10 && i + 1 < n && !strcmp(w[i + 1], "puluh")) {
        v *= 10;
        *used = 2;
        if (i + 2 < n && !isdigit((unsigned char)w[i + 2][0])) {
            int u = word_num(w[i + 2]);
            if (u > 0 && u < 10 && !(i + 3 < n && (!strcmp(w[i + 3], "belas") || !strcmp(w[i + 3], "puluh")))) { v += u; *used = 3; }
        }
        return v;
    }
    if (v >= 20 && v % 10 == 0 && word && i + 1 < n) {
        int u = word_num(w[i + 1]);
        if (u > 0 && u < 10) { v += u; *used = 2; }
    }
    return v;
}
static bool unit_hour(const char *w) { return strstr(w, "hour") || !strcmp(w, "jam"); }
static bool unit_min(const char *w) {
    return strstr(w, "minute") || !strcmp(w, "min") || !strcmp(w, "minit") || !strcmp(w, "menit") || !strcmp(w, "mnt");
}
// A length of time in minutes: "ten minutes", "an hour", "satu jam", "setengah jam" (30), "satu setengah jam" (90),
// "seperempat jam" (15), "sejam", "half an hour". *unit: a unit word was said (minutes / hours).
// Without a unit the first number counts as minutes ("timer 10"). -1 = no number.
static int dur_of(const char *t, bool *unit) {
    char w[MAXW][16];
    int n = words_of(t, w), used;
    *unit = true;
    for (int i = 0; i < n; i++) {
        if (!strcmp(w[i], "sejam")) return 60;
        if (!strcmp(w[i], "half") && i + 2 < n && unit_hour(w[i + 2])) return 30;   // "half an hour"
        if ((!strcmp(w[i], "setengah") || !strcmp(w[i], "seperempat") || !strcmp(w[i], "suku")) && i + 1 < n && unit_hour(w[i + 1]))
            return w[i][2] == 't' ? 30 : 15;
        int v = num_at(w, n, i, &used);
        if (v == -2 && i + 1 < n && strstr(w[i + 1], "hour")) { v = 1; }
        if (v < 0) continue;
        int j = i + used, extra = 0;
        if (j < n && (!strcmp(w[j], "setengah") || !strcmp(w[j], "half")) && j + 1 < n) { extra = 30; j++; }   // "satu setengah jam"
        if (j < n && !strcmp(w[j], "and") && j + 2 < n && !strcmp(w[j + 1], "a") && !strcmp(w[j + 2], "half")) { extra = 30; j += 3; }
        if (j < n && unit_hour(w[j]) && !(i > 0 && (!strcmp(w[i - 1], "jam") || !strcmp(w[i - 1], "pukul")))) return v * 60 + extra;
        if (j < n && unit_min(w[j])) return v;
    }
    *unit = false;   // no unit: the first plain number (not the hour in "jam 6")
    for (int i = 0; i < n; i++) {
        int v = num_at(w, n, i, &used);
        if (v >= 0 && !(i > 0 && (!strcmp(w[i - 1], "jam") || !strcmp(w[i - 1], "pukul")))) return v;
    }
    return -1;
}
// A clock time: "for six thirty", "at 5:45", "jam 6 pagi", "seven o clock pm", Indonesian "jam setengah enam"
// (5:30: half before six), "jam 5 lewat seperempat" (5:15), "jam 6 kurang seperempat" (5:45),
// "jam 7 lewat 10 menit", "jam 1 siang" (13:00), "jam 9 malam" (21:00). -1 = no time found.
static int clock_of(const char *t) {
    char w[MAXW][16];
    int n = words_of(t, w), used;
    for (int i = 0; i < n; i++) {
        int h, mi = 0, j;
        if (!strcmp(w[i], "setengah") && i + 1 < n) {   // "setengah enam" = 5:30
            h = num_at(w, n, i + 1, &used);
            if (h < 1 || h > 24) continue;
            h -= 1;
            mi = 30;
            j = i + 1 + used;
        } else {
            h = num_at(w, n, i, &used);
            if (h < 0 || h > 23) continue;
            j = i + used;
            if (j < n && unit_min(w[j])) continue;                       // "30 menit sebelum": not a clock time
            if (j < n && unit_hour(w[j]) && strcmp(w[i > 0 ? i - 1 : i], "jam")) continue;   // "satu jam": a length
            if (j < n && !strcmp(w[j], "o")) j++;                        // "o clock"
            if (j < n && (!strcmp(w[j], "clock") || !strcmp(w[j], "oclock"))) j++;
            else if (j < n && (!strcmp(w[j], "lewat") || !strcmp(w[j], "lebih") || !strcmp(w[j], "kurang"))) {
                bool less = w[j][0] == 'k';
                int m = -1, u = 1;
                if (j + 1 < n && !strcmp(w[j + 1], "seperempat")) m = 15;
                else if (j + 1 < n && !strcmp(w[j + 1], "setengah")) m = 30;
                else if (j + 1 < n) m = num_at(w, n, j + 1, &u);
                if (m > 0 && m < 60) {
                    j += 1 + u;
                    if (j < n && unit_min(w[j])) j++;
                    if (less) { h = (h + 23) % 24; mi = 60 - m; }
                    else mi = m;
                }
            } else if (j < n) {
                int u, m = num_at(w, n, j, &u);
                if (m >= 0 && m < 60) { mi = m; j += u; }
                if (j < n && unit_min(w[j])) j++;
            }
        }
        bool pm = false, am = false, noon = false, night = false;
        for (int k = j; k < n && k < j + 3; k++) {
            if (!strcmp(w[k], "pm") || !strcmp(w[k], "petang") || !strcmp(w[k], "sore") ||
                !strcmp(w[k], "evening") || (!strcmp(w[k], "p") && k + 1 < n && !strcmp(w[k + 1], "m"))) pm = true;
            if (!strcmp(w[k], "malam") || !strcmp(w[k], "night")) night = true;
            if (!strcmp(w[k], "siang") || !strcmp(w[k], "tengahari")) noon = true;
            if (!strcmp(w[k], "am") || !strcmp(w[k], "pagi") || !strcmp(w[k], "morning") ||
                (!strcmp(w[k], "a") && k + 1 < n && !strcmp(w[k + 1], "m"))) am = true;
        }
        if (night) { if (h == 12) h = 0; else if (h >= 5 && h < 12) h += 12; }   // "jam 9 malam" 21:00, "jam 12 malam" 0:00
        else if (noon) { if (h >= 1 && h <= 6) h += 12; }                                       // "jam 1 siang"; "jam 11 siang" stays
        else if (pm && h < 12) h += 12;
        else if (am && h == 12) h = 0;
        else if (!am && !pm && h >= 1 && h <= 3) h += 12;   // "set alarm for two": the afternoon
        return h * 60 + mi;
    }
    return -1;
}

static void say_alarm(char *out, int max, int slot) {   // "Alarm set for 06:30 tomorrow, in 8 h 12 min."
    const settings_t *st = svc_settings();
    const alarm_t *a = &st->alarm[slot];
    int64_t in = alarm_in(a);
    dt_t at, now = now_local();
    dt_local(svc_now() + in, st->tz_min, &at);
    char hm[16];
    fmt_hm(hm, at.h * 60 + at.mi, st->h24);
    const char *day = at.d == now.d ? T("today") : T("tomorrow");
    int hh = (int)(in / 3600), mm = (int)(in / 60 % 60);
    if (a->prayer >= 0 && a->offset < 0)
        snprintf(out, max, T("Alarm %d min before %s, %s %s, in %d h %d min."), -a->offset, PRAYER[a->prayer], hm, day, hh, mm);
    else if (a->prayer >= 0 && a->offset > 0)
        snprintf(out, max, T("Alarm %d min after %s, %s %s, in %d h %d min."), a->offset, PRAYER[a->prayer], hm, day, hh, mm);
    else if (a->prayer >= 0) snprintf(out, max, T("Alarm at %s, %s %s, in %d h %d min."), PRAYER[a->prayer], hm, day, hh, mm);
    else snprintf(out, max, T("Alarm %s %s, in %d h %d min."), hm, day, hh, mm);
}

// Understands one phrase and writes the answer. Exported for tests and for the device.
void voice_answer(const char *said, char *out, int max) {
    char t[96];
    int n = 0;
    for (; said[n] && n < 95; n++) t[n] = (char)tolower((unsigned char)said[n]);
    t[n] = 0;
    const settings_t *st = svc_settings();
    dt_t now = now_local();
    char hm[16];
    static const char *const ON[] = {" on", "nyala", "hidup", "buka", NULL};
    static const char *const OFF[] = {" off", "mati", "padam", "tutup", NULL};


    // alarms: "set alarm for six thirty", "kejutkan saya jam 5.30 pagi", "wake me up 30 minutes before subuh"
    static const char *const STOPW[] = {"stop", "berhenti", "matikan", "dismiss", "hentikan", "diam", NULL};
    static const char *const SNOOZEW[] = {"snooze", "tunda", "later", "nanti", NULL};
    static const char *const ALLW[] = {"all", "semua", NULL};
    if (alarm_ringing() && (any(t, STOPW) || any(t, SNOOZEW))) {
        if (any(t, SNOOZEW)) { alarm_snooze(); snprintf(out, max, T("Snoozed for 9 minutes.")); }
        else { alarm_stop(); snprintf(out, max, T("Alarm stopped. Good morning!")); }
        return;
    }
    if (any(t, (const char *const[]){"alarm", "wake me", "bangunkan", "bangunin", "kejutkan", "snooze", "tunda", NULL})) {
        if (any(t, SNOOZEW)) { snprintf(out, max, T("No alarm is ringing.")); return; }
        if (any(t, STOPW) && !any(t, ALLW)) { snprintf(out, max, T("No alarm is ringing.")); return; }
        if (any(t, (const char *const[]){"cancel", "batal", "padam", " off", "all alarms", "hapus", "semua alarm", "matikan semua", NULL})) {
            int k = alarm_cancel_all();
            if (!k) snprintf(out, max, T("There were no alarms on."));
            else if (k == 1) snprintf(out, max, T("%d alarm switched off."), k);
            else snprintf(out, max, T("%d alarms switched off."), k);
            return;
        }
        if (any(t, (const char *const[]){"when", "bila ", "what time", "my alarm", "next alarm", "pukul berapa", "jam berapa",
                                         "kapan", "alarm saya", "alarm berikut", NULL})) {
            int64_t in;
            int i = alarm_next(&in);
            if (i < 0) snprintf(out, max, T("No alarm is set."));
            else say_alarm(out, max, i);
            return;
        }
        int pr = find_prayer(t), slot;
        bool unit;
        int dur = dur_of(t, &unit);
        if (pr >= 0) {   // around a prayer time
            int v = dur, off = 0;
            bool after = any(t, (const char *const[]){"after", "selepas", "sesudah", "setelah", "lepas", NULL});
            bool before = any(t, (const char *const[]){"before", "sebelum", NULL});
            if (before) off = -(v > 0 ? v : 30);
            else if (after) off = v > 0 ? v : 15;
            if (off < -90) off = -90;
            if (off > 90) off = 90;
            slot = alarm_set_once(pr, off);
        } else if (unit && dur > 0 && dur < 1440 && any(t, (const char *const[]){" lagi", "from now", " in ", NULL})) {
            // "alarm 30 menit lagi", "wake me in an hour": from now
            slot = alarm_set_once(-1, (now.h * 60 + now.mi + dur) % 1440);
        } else {
            int m = clock_of(t);
            if (m < 0) { snprintf(out, max, T("Say a time, for example: set alarm for six thirty.")); return; }
            slot = alarm_set_once(-1, m);
        }
        if (slot < 0) { snprintf(out, max, T("All %d alarms are in use: switch one off in Clock first."), ALARM_N); return; }
        say_alarm(out, max, slot);
        return;
    }
    // lights and devices: "lampu ruang tamu off", "turn on the kitchen light", "matikan lampu teras"
    if (any(t, (const char *const[]){"lampu", "light", "kipas", "fan", "aircond", "air con", "ac ", NULL})) {
        static const struct { const char *word, *room; } ROOMS[] = {
            {"ruang tamu", "Living"}, {"ruang keluarga", "Living"}, {"ruang tengah", "Living"}, {"living", "Living"},
            {"dapur", "Kitchen"}, {"kitchen", "Kitchen"},
            {"porch", "Outside"}, {"outside", "Outside"}, {"luar", "Outside"}, {"depan", "Outside"}, {"teras", "Outside"},
            {"halaman", "Outside"}, {"garasi", "Outside"},
            {"bilik", "Bedroom"}, {"kamar", "Bedroom"}, {"bedroom", "Bedroom"}};
        const char *room = NULL;
        for (size_t i = 0; i < sizeof ROOMS / sizeof ROOMS[0]; i++)
            if (has(t, ROOMS[i].word)) room = ROOMS[i].room;
        int want = any(t, ON) ? 1 : any(t, OFF) ? 0 : -1;
        int kind = any(t, (const char *const[]){"kipas", "fan", NULL}) ? DEV_FAN
                 : any(t, (const char *const[]){"aircond", "air con", "ac ", NULL}) ? DEV_AC : DEV_LIGHT;
        hdev_t d[24];
        int nd = svc_home_list(d, 24), hit = 0;
        for (int i = 0; i < nd; i++) {
            if (d[i].kind != kind || (room && strcmp(d[i].room, room))) continue;
            if (want < 0 || d[i].on != want) svc_home_toggle(d[i].id);
            snprintf(out, max, (want < 0 ? !d[i].on : want) ? T("%s is now on.") : T("%s is now off."), T(d[i].name));
            hit = 1;
            break;
        }
        if (!hit) snprintf(out, max, T("I could not find that device."));
        return;
    }
    // "berapa lama lagi maghrib", "when is asar", "next prayer"
    int p = find_prayer(t);
    if (p >= 0 || any(t, (const char *const[]){"solat", "sholat", "shalat", "prayer", "azan", NULL})) {
        if (p < 0) {
            next_prayer_t np = next_prayer();
            char cd[24];
            fmt_hm(hm, np.at_min, st->h24);
            fmt_countdown(cd, np.secs_left);
            snprintf(out, max, T("Next is %s at %s, in %s."), PRAYER[np.idx], hm, cd);
            return;
        }
        int tt[PR_N];
        prayer_times(now.y, now.m, now.d, tt);
        fmt_hm(hm, tt[p], st->h24);
        int left = tt[p] - (now.h * 60 + now.mi);
        if (left > 0) snprintf(out, max, T("%s is at %s, in %d h %d min."), PRAYER[p], hm, left / 60, left % 60);
        else {   // over for today: tomorrow's time
            int y, m, d;
            civil_from_days(days_from_civil(now.y, now.m, now.d) + 1, &y, &m, &d);
            prayer_times(y, m, d, tt);
            fmt_hm(hm, tt[p], st->h24);
            left = 1440 - (now.h * 60 + now.mi) + tt[p];
            snprintf(out, max, T("%s is tomorrow at %s, in %d h %d min."), PRAYER[p], hm, left / 60, left % 60);
        }
        return;
    }
    if (any(t, (const char *const[]){"cuaca", "weather", "hujan", "rain", NULL})) {
        const weather_t *w = svc_weather();
        if (!w->valid) { snprintf(out, max, T("I have no weather yet.")); return; }
        int peak = 0, at = 0;
        for (int i = 0; i < 12; i++)
            if (w->hourly_rain[i] > peak) { peak = w->hourly_rain[i]; at = (now.h + i) % 24; }
        if (peak >= 50)
            snprintf(out, max, T("%.0f degrees, %s. Rain likely around %02d:00 (%d%%)."), w->temp, T(wmo_text(w->code)), at, peak);
        else snprintf(out, max, T("%.0f degrees, %s. Little chance of rain."), w->temp, T(wmo_text(w->code)));
        return;
    }
    // "putar surah yasin", "putar surat yasin", "play surah al-kahf", "stop quran", "hentikan quran"
    if (any(t, (const char *const[]){"surah", "surat", "quran", "mengaji", "ngaji", "murottal", "murotal", NULL})) {
        if (any(t, (const char *const[]){"stop", "berhenti", "henti", "matikan", NULL})) {
            svc_quran_play(0);
            snprintf(out, max, T("Quran stopped."));
            return;
        }
        char said_n[96];
        spell(t, said_n, sizeof said_n);
        int best = 0;
        for (int i = 0; i < 114 && !best; i++) {   // the name without "Al-", "An-", spelled loosely
            const char *n = SURAH[i].name;
            const char *dash = strchr(n, '-');
            char key[32];
            spell(dash && dash - n <= 3 ? dash + 1 : n, key, sizeof key);
            if (strlen(key) >= 4 && has(said_n, key)) best = i + 1;
        }
        if (!best && has(t, "yasin")) best = 36;
        if (!best) best = 18;
        svc_quran_play(best);
        snprintf(out, max, T("Playing Surah %s."), SURAH[best - 1].name);
        return;
    }
    // "tambah susu ke senarai", "tambah susu ke daftar belanja", "add milk to the shopping list"
    if (any(t, (const char *const[]){"senarai", "shopping", "beli ", "belanja", NULL})) {
        char item[64] = "";
        const char *w = strstr(t, "tambah ") ? strstr(t, "tambah ") + 7 : strstr(t, "add ") ? strstr(t, "add ") + 4 : NULL;
        if (w) {
            snprintf(item, sizeof item, "%s", w);
            char *cut = strstr(item, " ke ");
            if (!cut) cut = strstr(item, " to ");
            if (cut) *cut = 0;
        }
        if (!item[0]) { snprintf(out, max, T("What should I add? Say: tambah susu ke senarai.")); return; }
        if (item[0] >= 'a' && item[0] <= 'z') item[0] -= 32;
        svc_family_add(FAM_SHOP, item, -1);
        snprintf(out, max, T("%s is on the shopping list."), item);
        return;
    }
    if (any(t, (const char *const[]){"timer", "pemasa", "time is left", "time left", NULL})) {
        int left = focus_left();
        if (any(t, (const char *const[]){"cancel", "stop", "batal", "berhenti", "henti", "matikan", NULL})) {
            focus_cancel();
            snprintf(out, max, left >= 0 ? T("Timer cancelled.") : T("No timer was running."));
            return;
        }
        if (any(t, (const char *const[]){"left", "lagi", "how much", "berapa", "sisa", NULL})) {
            if (left < 0) snprintf(out, max, T("No timer is running."));
            else snprintf(out, max, T("%d min %02d s left."), left / 60, left % 60);
            return;
        }
        bool unit;
        int m = dur_of(t, &unit);
        if (m <= 0 || m > 180) m = 5;
        focus_start(m);
        snprintf(out, max, m == 1 ? T("Timer set for %d minute.") : T("Timer set for %d minutes."), m);
        return;
    }
    if (any(t, (const char *const[]){"sekolah", "school", NULL}) && any(t, (const char *const[]){"cuti", "libur", "holiday", "buka", "masuk", NULL})) {
        int ns = school_count();
        if (!ns) { snprintf(out, max, T("No school chosen: Settings > Family + alerts > School holidays.")); return; }
        out[0] = 0;
        for (int k = 0; k < ns; k++) {
            sbreak_t sb;
            char one[128], who[24] = "";
            int sl = school_next(k, now.y, now.m, now.d, &sb);
            if (ns > 1) snprintf(who, sizeof who, "%s: ", school_short(k));
            if (sl < 0) snprintf(one, sizeof one, T("%sthe next school calendar is not out yet."), who);
            else if (sl == 0) {
                int nd = school_days_left(&sb, now.y, now.m, now.d) + 1;
                snprintf(one, sizeof one, nd == 1 ? T("%s%s now, school again in %d day.") : T("%s%s now, school again in %d days."),
                         who, T(sb.name), nd);
            } else
                snprintf(one, sizeof one, sl == 1 ? T("%s%s from %d %s, in %d day.") : T("%s%s from %d %s, in %d days."), who,
                         T(sb.name), (int)(sb.from % 100), MONTH[sb.from / 100 % 100 - 1], sl);
            int len = (int)strlen(out);
            snprintf(out + len, max - len, "%s%s", len ? " " : "", one);
        }
        return;
    }
    if (any(t, (const char *const[]){"cuti", "libur", "holiday", NULL})) {
        holiday_t h[2];
        int n = holidays_next(now.y, now.m, now.d, 366, h, 2);
        if (!n) { snprintf(out, max, T("No public holiday in the next 12 months.")); return; }
        int left = (int)(days_from_civil(h[0].y, h[0].m, h[0].d) - days_from_civil(now.y, now.m, now.d));
        const char *name = T(h[0].name), *wd = WDAY[weekday(h[0].y, h[0].m, h[0].d)], *mo = MONTH[h[0].m - 1];
        if (left == 0) snprintf(out, max, T("%s, %s %d %s: today."), name, wd, h[0].d, mo);
        else if (left == 1) snprintf(out, max, T("%s, %s %d %s: tomorrow."), name, wd, h[0].d, mo);
        else snprintf(out, max, T("%s, %s %d %s: soon. In %d days."), name, wd, h[0].d, mo, left);
        return;
    }
    if (any(t, (const char *const[]){"udara", "jerebu", "asap", "air quality", "haze", NULL})) {
        const air_t *a = svc_air();
        if (!a->valid) snprintf(out, max, T("I have no air quality data yet."));
        else snprintf(out, max, T("Air quality %d, %s. PM2.5 %.0f."), a->aqi, T(aqi_label(a->aqi)), a->pm25);
        return;
    }
    if (any(t, (const char *const[]){"good night", "selamat malam", "selamat tidur", NULL})) {
        int64_t in;
        int i = alarm_next(&in);
        ui_open(&APP_NIGHT);
        if (i >= 0 && in < 86400) {
            say_alarm(out, max, i);
            int l = (int)strlen(out);
            snprintf(out + l, max - l, " %s", T("Good night."));
        } else snprintf(out, max, T("Good night. No alarm is set."));
        return;
    }
    if (any(t, (const char *const[]){"good morning", "selamat pagi", NULL})) {
        next_prayer_t np = next_prayer();
        const weather_t *w = svc_weather();
        char cd[24];
        fmt_hm(hm, np.at_min, st->h24);
        fmt_countdown(cd, np.secs_left);
        int l = snprintf(out, max, T("Good morning! %s %d %s."), WDAY[now.wday], now.d, MONTH[now.m - 1]);
        if (w->valid && l < max) {
            l += snprintf(out + l, max - l, " ");
            l += snprintf(out + l, max - l, T("%.0f degrees, %s."), w->temp, T(wmo_text(w->code)));
        }
        if (l < max) l += snprintf(out + l, max - l, " ");
        if (l < max) snprintf(out + l, max - l, T("%s at %s, in %s."), PRAYER[np.idx], hm, cd);
        return;
    }
    if (any(t, (const char *const[]){"tarikh", "tanggal", "hijri", "date", "hari apa", NULL})) {
        hijri_t h = hijri_from_civil(now.y, now.m, now.d, st->hijri_adj);
        snprintf(out, max, T("%s %d %s %d, %d %s %d H."), WDAY[now.wday], now.d, MONTH[now.m - 1], now.y, h.d, HMONTH[h.m - 1], h.y);
        return;
    }
    if (any(t, (const char *const[]){"jam berapa", "pukul", "time", "sekarang jam", NULL})) {
        fmt_hm(hm, now.h * 60 + now.mi, st->h24);
        snprintf(out, max, T("It is %s."), hm);
        return;
    }
    snprintf(out, max, T("Sorry, I did not get that. Try: lights, prayer times, weather, timer, holidays, air, surah, shopping list."));
}

static void add_log(const char *q, const char *a) {
    if (s_nlog == LOG_N) {
        memmove(&s_log[0], &s_log[1], sizeof s_log[0] * (LOG_N - 1));
        s_nlog--;
    }
    snprintf(s_log[s_nlog].q, sizeof s_log[0].q, "%s", q);
    snprintf(s_log[s_nlog].a, sizeof s_log[0].a, "%s", a);
    s_nlog++;
}

static void paint_log(void) {
    lv_obj_clean(v_log);
    int y = 0;
    for (int i = s_nlog - 1; i >= 0 && y < 400; i--) {
        lv_obj_t *q = ui_label(v_log, &font_m, C_MUTED, s_log[i].q);
        lv_obj_set_pos(q, 0, y);
        lv_obj_set_width(q, 380);
        lv_obj_t *a = ui_label(v_log, &font_m, C_TEXT, s_log[i].a);
        lv_obj_set_pos(a, 16, y + 26);
        lv_obj_set_width(a, 364);
        lv_obj_set_style_border_side(a, LV_BORDER_SIDE_LEFT, 0);
        lv_obj_set_style_border_width(a, 3, 0);
        lv_obj_set_style_border_color(a, lv_color_hex(A_VOICE), 0);
        lv_obj_set_style_pad_left(a, 10, 0);
        lv_obj_update_layout(a);
        y += 26 + lv_obj_get_height(a) + 18;
    }
}

static void mic(lv_event_t *e) { (void)e; svc_voice_start(); }

// ---------- options: wake word, where speech becomes text, Google key; and the command list ----------
static void opt_draw(int page);
static void opt_close(lv_event_t *e) { (void)e; lv_obj_clean(lv_layer_top()); ui_open(&APP_VOICE); }
static void opt_wake(lv_event_t *e) {
    svc_settings()->voice_wake = (int)(intptr_t)lv_event_get_user_data(e);
    svc_settings_save();
    opt_draw(0);
}
static void opt_engine(lv_event_t *e) {
    svc_settings()->voice_engine = (int)(intptr_t)lv_event_get_user_data(e);
    svc_settings_save();
    opt_draw(0);
}
static void key_done(const char *text, void *user) {
    (void)user;
    settings_t *st = svc_settings();
    snprintf(st->google_key, sizeof st->google_key, "%s", text);
    svc_settings_save();
    opt_draw(0);
}
static void opt_key(lv_event_t *e) {
    (void)e;
    lv_obj_clean(lv_layer_top());
    ui_keyboard_ex(T("Google Speech-to-Text API key"), svc_settings()->google_key, 63, true, key_done, NULL);
}
static void opt_page(lv_event_t *e) { opt_draw((int)(intptr_t)lv_event_get_user_data(e)); }

static lv_obj_t *opt_chip(lv_obj_t *p, int x, int y, int w, const char *t, bool on, lv_event_cb_t cb, int v) {
    lv_obj_t *b = ui_button(p, x, y, w, 48, NULL, t, on ? A_VOICE : C_CARD2, cb, (void *)(intptr_t)v);
    if (on) {
        lv_obj_set_style_bg_color(b, lv_color_hex(A_VOICE), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(0x04202C), 0);
    }
    return b;
}

static void opt_draw(int page) {
    const settings_t *st = svc_settings();
    lv_obj_t *top = lv_layer_top();
    lv_obj_clean(top);
    lv_obj_t *dim = ui_box(top, 0, 0, SCR_W, SCR_H);
    lv_obj_add_flag(dim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(dim, opt_close, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(dim, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(dim, LV_OPA_60, 0);
    lv_obj_t *c = ui_card(top, 62, 30, 900, 540);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    opt_chip(c, 20, 14, 150, T("Options"), page == 0, opt_page, 0);
    opt_chip(c, 180, 14, 200, T("What can I say"), page == 1, opt_page, 1);
    ui_button(c, 770, 14, 110, 48, IC_CHECK, T("Done"), A_PRAY, opt_close, NULL);
    if (page == 1) {   // the offline commands, by group
        char b[64];
        snprintf(b, sizeof b, T("%d English phrases, understood without internet:"), VOICE_CMDS_N);
        ui_text_at(c, 24, 78, &font_s, C_MUTED, b);
        lv_obj_t *l = ui_box(c, 20, 104, 860, 420);
        lv_obj_add_flag(l, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(l, LV_DIR_VER);
        int y = 0;
        for (int i = 0; i < VOICE_CMDS_N;) {
            const char *g = VOICE_CMDS[i].group;
            ui_text_at(l, 4, y, &font_m, A_VOICE, g);
            static char line[1600];
            line[0] = 0;
            for (; i < VOICE_CMDS_N && !strcmp(VOICE_CMDS[i].group, g); i++) {
                int len = (int)strlen(line);
                snprintf(line + len, sizeof line - len, "%s\"%s\"", len ? "   " : "", VOICE_CMDS[i].phrase);
            }
            lv_obj_t *t = ui_text_at(l, 110, y + 2, &font_s, C_TEXT, line);
            lv_obj_set_width(t, 730);
            lv_obj_update_layout(t);
            y += (lv_obj_get_height(t) > 24 ? lv_obj_get_height(t) : 24) + 14;
        }
        return;
    }
    ui_text_at(c, 24, 80, &font_s, C_MUTED, T("WAKE WORD  (heard on the display itself, no internet)"));
    for (int i = 0; i < VOICE_WAKE_N; i++) opt_chip(c, 24 + i * 170, 106, 160, VOICE_WAKE[i].name, st->voice_wake == i, opt_wake, i);
    opt_chip(c, 24 + VOICE_WAKE_N * 170, 106, 160, T("Tap only"), st->voice_wake < 0, opt_wake, -1);
    ui_text_at(c, 24, 184, &font_s, C_MUTED, T("SPEECH TO TEXT"));
    static const char *const ENG[3] = {N_("Offline commands"), "Offline + Google", N_("Google only")};
    for (int i = 0; i < 3; i++) opt_chip(c, 24 + i * 250, 210, 240, ENG[i], st->voice_engine == i, opt_engine, i);
    static const char *const WHY[3] = {
        N_("English commands from the list (What can I say), on the display. Nothing leaves the house."),
        N_("The list first; anything else (also Malay and Indonesian) is sent to Google Speech-to-Text."),
        N_("Every phrase goes to Google: free speech in English, Malay or Indonesian. Needs internet.")};
    lv_obj_t *w = ui_text_at(c, 24, 270, &font_m, C_TEXT, WHY[st->voice_engine % 3]);
    lv_obj_set_width(w, 850);
    ui_text_at(c, 24, 340, &font_s, C_MUTED, T("GOOGLE SPEECH-TO-TEXT KEY"));
    char b[96];
    size_t kl = strlen(st->google_key);
    if (kl > 4) snprintf(b, sizeof b, T("Key set (...%s)"), st->google_key + kl - 4);
    else snprintf(b, sizeof b, "%s", T("No key: Google is not used"));
    ui_text_at(c, 24, 370, &font_m, kl > 4 ? C_GOOD : C_WARN, b);
    ui_button(c, 640, 358, 240, 52, IC_SETTINGS, kl ? T("Change key") : T("Enter key"), A_VOICE, opt_key, NULL);
    lv_obj_t *n = ui_text_at(c, 24, 430, &font_s, C_DIM,
        T("Google Cloud console: enable Cloud Speech-to-Text API, then APIs & Services > Credentials > Create API key (restrict it to that API). Also on the phone page (Settings). About 60 free minutes a month, then paid per use; the sound of a phrase is sent to Google only after the wake word or a tap."));
    lv_obj_set_width(n, 850);
}

static void opts(lv_event_t *e) { opt_draw((int)(intptr_t)lv_event_get_user_data(e)); }
void voice_options(int page) { opt_draw(page); }   // simulator screenshots

static void build(lv_obj_t *body) {
    voice_t v;
    svc_voice(&v);
    const settings_t *st = svc_settings();
    lv_obj_t *l = ui_box(body, 24, 8, 440, 512);
    v_ring = lv_arc_create(l);
    lv_obj_set_size(v_ring, 240, 240);
    lv_obj_align(v_ring, LV_ALIGN_TOP_MID, 0, 10);
    lv_arc_set_bg_angles(v_ring, 0, 360);
    lv_arc_set_rotation(v_ring, 270);
    lv_arc_set_range(v_ring, 0, 100);
    lv_obj_remove_style(v_ring, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(v_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(v_ring, 10, 0);
    lv_obj_set_style_arc_width(v_ring, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(v_ring, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_arc_color(v_ring, lv_color_hex(A_VOICE), LV_PART_INDICATOR);
    v_mic = ui_box(l, 0, 0, 184, 184);
    lv_obj_align_to(v_mic, v_ring, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(v_mic, 92, 0);
    lv_obj_set_style_bg_opa(v_mic, LV_OPA_COVER, 0);
    lv_obj_add_flag(v_mic, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(v_mic, mic, LV_EVENT_CLICKED, NULL);
    lv_obj_center(ui_label(v_mic, &icon_64, C_TEXT, v.state == VOICE_OFF ? IC_MIC_OFF : IC_MIC));
    v_state = ui_label(l, &font_l, C_TEXT, "");
    lv_label_set_long_mode(v_state, LV_LABEL_LONG_MODE_DOTS);   // a long note stays on one line
    lv_obj_set_size(v_state, 440, 34);
    lv_obj_set_style_text_align(v_state, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(v_state, LV_ALIGN_TOP_MID, 0, 266);
    char b[320];
    const char *wake = st->voice_wake >= 0 && st->voice_wake < VOICE_WAKE_N ? VOICE_WAKE[st->voice_wake].name : NULL;
    static const char EX[] = "\"set alarm for six thirty\"  \xC2\xB7  \"next prayer\"\n"
                             "\"turn off the living room light\"  \xC2\xB7  \"weather today\"\n"
                             "\"set timer for ten minutes\"  \xC2\xB7  \"play surah yasin\"";
    // offline commands are English only; with Google the examples follow the screen language
    const char *ex = st->voice_engine == 0 ? EX
        : T("\"set alarm for six thirty\"  \xC2\xB7  \"next prayer\"\n\"turn off the living room light\"  \xC2\xB7  \"weather today\"\n\"set timer for ten minutes\"  \xC2\xB7  \"play surah yasin\"");
    if (wake) snprintf(b, sizeof b, T("Say \"%s\" or tap the microphone, then:\n%s"), wake, ex);
    else snprintf(b, sizeof b, T("Tap the microphone, then say:\n%s"), ex);
    lv_obj_t *hint = ui_label(l, &font_s, C_DIM, b);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 310);
    static const char *const ENG[3] = {"Offline", "Offline + Google", "Google"};
    snprintf(b, sizeof b, "%s  \xC2\xB7  %s", wake ? wake : T("Tap only"), ENG[st->voice_engine % 3]);
    ui_button(l, 0, 448, 250, 56, IC_SETTINGS, b, A_VOICE, opts, (void *)0);
    ui_button(l, 262, 448, 178, 56, NULL, T("What can I say"), A_VOICE, opts, (void *)1);
    lv_obj_t *c = ui_card(body, 480, 8, 432, 512);
    ui_text_at(c, 20, 16, &font_s, C_MUTED, T("CONVERSATION"));
    v_log = ui_box(c, 20, 50, 392, 450);
    paint_log();
    if (v.state == VOICE_OFF) {
        lv_obj_t *off = ui_text_at(c, 20, 470, &font_s, C_WARN, v.note[0] ? v.note : T("Microphone off"));
        lv_obj_set_width(off, 392);
    }
}

static void tick(void) {
    voice_t v;
    svc_voice(&v);
    static const char *const NAME[] = {N_("Microphone off"), N_("Ready"), N_("Listening..."), N_("Thinking..."), N_("Answering")};
    ui_set_text(v_state, (v.state == VOICE_IDLE || v.state == VOICE_OFF) && v.note[0] ? v.note : NAME[v.state]);
    bool live = v.state == VOICE_LISTEN || v.state == VOICE_THINK || v.state == VOICE_SPEAK;
    lv_obj_set_style_bg_color(v_mic, live ? lv_color_hex(A_VOICE) : ui_mix(C_CARD2, A_VOICE, 25), 0);
    lv_arc_set_value(v_ring, v.state == VOICE_LISTEN ? v.level : v.state == VOICE_THINK ? 100 : 0);
    char said[96], ans[320];
    if (svc_voice_take(said, sizeof said)) {
        voice_answer(said, ans, sizeof ans);
        add_log(said, ans);
        paint_log();
    }
}

const app_t APP_VOICE = {"voice", N_("Voice"), IC_MIC, N_("Hi ESP: alarms, lights, prayer times, weather, timer, Quran by voice"),
                         A_VOICE, build, tick, false, false};
