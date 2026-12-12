// HomeDeck — portable calculations (see core.h).
#include "core.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "icons.h"
#include "svc.h"

const char *MONTH[12] = {"January", "February", "March", "April", "May", "June", "July",
                               "August", "September", "October", "November", "December"};
const char *MONTH3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
const char *WDAY[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char *WDAY3[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char *HMONTH[12] = {"Muharram", "Safar", "Rabiulawal", "Rabiulakhir", "Jamadilawal",
                                "Jamadilakhir", "Rejab", "Syaaban", "Ramadan", "Syawal",
                                "Zulkaedah", "Zulhijjah"};
const char *PRAYER[PR_N] = {"Subuh", "Syuruk", "Zohor", "Asar", "Maghrib", "Isyak"};

// ---------- civil calendar (Howard Hinnant's algorithms, proleptic Gregorian) ----------
int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468;
}

void civil_from_days(int64_t z, int *y, int *m, int *d) {
    z += 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t yy = (int64_t)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yy + (*m <= 2));
}

int days_in_month(int y, int m) {
    static const int n[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return m == 2 && leap ? 29 : n[m - 1];
}

int weekday(int y, int m, int d) {
    int64_t z = days_from_civil(y, m, d);
    return (int)((z % 7 + 11) % 7);  // 1970-01-01 was a Thursday
}

void dt_local(int64_t utc, int tz_min, dt_t *o) {
    int64_t t = utc + (int64_t)tz_min * 60;
    int64_t days = t >= 0 ? t / 86400 : (t - 86399) / 86400;
    int64_t sec = t - days * 86400;
    civil_from_days(days, &o->y, &o->m, &o->d);
    o->h = (int)(sec / 3600);
    o->mi = (int)(sec / 60 % 60);
    o->s = (int)(sec % 60);
    o->wday = weekday(o->y, o->m, o->d);
    o->yday = (int)(days - days_from_civil(o->y, 1, 1));
}

dt_t now_local(void) {
    dt_t t;
    dt_local(svc_now(), svc_settings()->tz_min, &t);
    return t;
}

// ---------- Hijri (arithmetical calendar, epoch 16 July 622 Julian = JDN 1948440) ----------
hijri_t hijri_from_civil(int y, int m, int d, int adj) {
    int64_t jdn = days_from_civil(y, m, d) + 2440588 + adj;
    int64_t l = jdn - 1948440 + 10632;
    int64_t n = (l - 1) / 10631;
    l = l - 10631 * n + 354;
    int64_t j = ((10985 - l) / 5316) * ((50 * l) / 17719) + (l / 5670) * ((43 * l) / 15238);
    l = l - ((30 - j) / 15) * ((17719 * j) / 50) - (j / 16) * ((15238 * j) / 43) + 29;
    hijri_t h;
    h.m = (int)((24 * l) / 709);
    h.d = (int)(l - (709 * h.m) / 24);
    h.y = (int)(30 * n + j - 30);
    return h;
}

// ---------- prayer times ----------
#define RAD 0.017453292519943295
static double wrapd(double v, double m) {
    v = fmod(v, m);
    return v < 0 ? v + m : v;
}

static void sun_pos(double jd, double *decl, double *eqt) {
    double d = jd - 2451545.0;
    double g = wrapd(357.529 + 0.98560028 * d, 360);
    double q = wrapd(280.459 + 0.98564736 * d, 360);
    double l = wrapd(q + 1.915 * sin(g * RAD) + 0.020 * sin(2 * g * RAD), 360);
    double e = 23.439 - 0.00000036 * d;
    double ra = atan2(cos(e * RAD) * sin(l * RAD), cos(l * RAD)) / RAD / 15;
    *decl = asin(sin(e * RAD) * sin(l * RAD)) / RAD;
    *eqt = q / 15 - wrapd(ra, 24);
}

static double hour_angle(double alt, double lat, double decl) {
    double x = (sin(alt * RAD) - sin(decl * RAD) * sin(lat * RAD)) / (cos(decl * RAD) * cos(lat * RAD));
    if (x < -1 || x > 1) return NAN;
    return acos(x) / RAD / 15;
}

void prayer_times(int y, int m, int d, int out[PR_N]) {
    const settings_t *s = svc_settings();
    double jd = (double)days_from_civil(y, m, d) + 2440587.5 - s->lon / 360;
    double t[PR_N] = {5, 6, 12, 13, 18, 18};
    double fajr = s->fajr_deg10 / 10.0, isha = s->isha_deg10 / 10.0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < PR_N; i++) {
            double decl, eqt;
            sun_pos(jd + (isnan(t[i]) ? 12 : t[i]) / 24, &decl, &eqt);
            double noon = wrapd(12 - eqt, 24);
            double alt = i == PR_FAJR ? -fajr : i == PR_ISHA ? -isha
                       : i == PR_ASR ? atan(1 / (s->asr_factor + tan(fabs(s->lat - decl) * RAD))) / RAD
                                     : -0.833;
            t[i] = i == PR_DHUHR ? noon : noon + (i < PR_DHUHR ? -1 : 1) * hour_angle(alt, s->lat, decl);
        }
    }
    if (!isnan(t[PR_SUNRISE]) && !isnan(t[PR_MAGHRIB])) {
        double night = 24 - (t[PR_MAGHRIB] - t[PR_SUNRISE]);
        if (isnan(t[PR_FAJR])) t[PR_FAJR] = t[PR_SUNRISE] - night / 2;
        if (isnan(t[PR_ISHA])) t[PR_ISHA] = t[PR_MAGHRIB] + night / 2;
    }
    for (int i = 0; i < PR_N; i++) {
        double h = t[i] + s->tz_min / 60.0 - s->lon / 15;
        if (isnan(h)) { out[i] = -1; continue; }
        // safety minutes: added to every time except sunrise, which is moved earlier
        int extra = i == PR_SUNRISE ? -s->ihtiyat_min : s->ihtiyat_min;
        int mm = (int)floor(h * 60 + 0.5) + extra;
        out[i] = mm < 0 || mm >= 1440 ? -1 : mm;
    }
}

int current_prayer(const int t[PR_N], int now_min) {
    int cur = -1;
    for (int i = 0; i < PR_N; i++)
        if (i != PR_SUNRISE && t[i] >= 0 && now_min >= t[i]) cur = i;
    if (cur == PR_FAJR && t[PR_SUNRISE] >= 0 && now_min >= t[PR_SUNRISE]) cur = PR_SUNRISE;
    return cur;
}

next_prayer_t next_prayer(void) {
    dt_t n = now_local();
    int now_min = n.h * 60 + n.mi;
    int t[PR_N];
    prayer_times(n.y, n.m, n.d, t);
    next_prayer_t r = {0};
    for (int i = 0; i < PR_N; i++) {
        if (i == PR_SUNRISE || t[i] < 0) continue;
        if (t[i] > now_min) {
            r.idx = i;
            r.at_min = t[i];
            r.secs_left = (int64_t)(t[i] - now_min) * 60 - n.s;
            return r;
        }
    }
    int64_t z = days_from_civil(n.y, n.m, n.d) + 1;
    int y, m, d;
    civil_from_days(z, &y, &m, &d);
    prayer_times(y, m, d, t);
    r.idx = PR_FAJR;
    r.at_min = t[PR_FAJR];
    r.tomorrow = true;
    r.secs_left = (int64_t)(1440 - now_min + t[PR_FAJR]) * 60 - n.s;
    return r;
}

double qibla_bearing(double lat, double lon) {
    const double klat = 21.4225 * RAD, klon = 39.8262 * RAD;
    double p = lat * RAD, dl = klon - lon * RAD;
    double b = atan2(sin(dl), cos(p) * tan(klat) - sin(p) * cos(dl)) / RAD;
    return wrapd(b, 360);
}

// ---------- weather codes ----------
const char *wmo_text(int c) {
    if (c == 0) return T("Clear sky");
    if (c <= 2) return T("Partly cloudy");
    if (c == 3) return T("Overcast");
    if (c == 45 || c == 48) return T("Fog");
    if (c >= 51 && c <= 57) return T("Drizzle");
    if (c >= 61 && c <= 67) return c >= 65 ? T("Heavy rain") : T("Rain");
    if (c >= 71 && c <= 77) return T("Snow");
    if (c >= 80 && c <= 82) return T("Showers");
    if (c >= 95) return T("Thunderstorm");
    return "--";
}

const char *wmo_icon(int c, bool night) {
    if (c == 0) return night ? IC_MOON : IC_SUN;
    if (c <= 2) return night ? IC_MOON_STAR : IC_CLOUD_SUN;
    if (c == 3 || c == 45 || c == 48) return IC_CLOUD;
    if (c >= 80 && c <= 82) return IC_CLOUD_SUN_RAIN;
    if (c >= 95) return IC_CLOUD_LIGHTNING;
    if (c >= 51) return IC_CLOUD_RAIN;
    return IC_CLOUD;
}

// ---------- formatting ----------
void fmt_hm(char *b, int min, bool h24) {
    if (min < 0) { strcpy(b, "--:--"); return; }
    int h = min / 60 % 24, m = min % 60;
    if (h24) sprintf(b, "%02d:%02d", h, m);
    else sprintf(b, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
}

void fmt_countdown(char *b, int64_t s) {
    if (s < 0) s = 0;
    if (s >= 3600) sprintf(b, T("%dh %02dm"), (int)(s / 3600), (int)(s / 60 % 60));
    else sprintf(b, T("%dm %02ds"), (int)(s / 60), (int)(s % 60));
}

// ---------- network watch entries ----------
bool watch_parse(const char *entry, watch_t *w) {
    memset(w, 0, sizeof *w);
    while (*entry == ' ') entry++;
    const char *eq = strchr(entry, '=');
    if (!eq || eq == entry) return false;
    snprintf(w->name, sizeof w->name, "%.*s", (int)(eq - entry), entry);
    const char *v = eq + 1;
    bool http = !strncmp(v, "http://", 7), https = !strncmp(v, "https://", 8);
    if (http) v += 7;
    else if (https) v += 8;
    const char *slash = strchr(v, '/');
    int hl = slash ? (int)(slash - v) : (int)strlen(v);
    char hp[64];
    snprintf(hp, sizeof hp, "%.*s", hl, v);
    char *colon = strrchr(hp, ':');
    w->port = http ? 80 : 443;
    if (colon) { *colon = 0; w->port = atoi(colon + 1); }
    else if (!http && !https) return false;   // plain entries need a port
    if (!hp[0] || w->port <= 0 || w->port > 65535) return false;
    snprintf(w->host, sizeof w->host, "%s", hp);
    if (http) snprintf(w->path, sizeof w->path, "%s", slash ? slash : "/");
    return true;
}
