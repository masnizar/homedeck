// HomeDeck — countries, Malaysian states, cities, prayer methods, weekends and public holidays.
// Everything here is built in, so a display with no network still knows its holidays and prayer times.
#include <stdio.h>
#include <string.h>
#include "core.h"
#include "svc.h"

const char *const COUNTRY[2] = {"Malaysia", "Indonesia"};
const char *const MY_STATE[16] = {"Johor", "Kedah", "Kelantan", "Melaka", "Negeri Sembilan", "Pahang", "Perak",
                                  "Perlis", "Pulau Pinang", "Sabah", "Sarawak", "Selangor", "Terengganu",
                                  "WP Kuala Lumpur", "WP Labuan", "WP Putrajaya"};
enum { JOHOR, KEDAH, KELANTAN, MELAKA, NSEMBILAN, PAHANG, PERAK, PERLIS, PENANG, SABAH, SARAWAK, SELANGOR,
       TERENGGANU, KL, LABUAN, PUTRAJAYA };

// Malaysia: the state capitals and large towns. Indonesia: province capitals and large cities
// (WIB +7, WITA +8, WIT +9). Prayer times are calculated from these coordinates.
const city_t CITIES[] = {
    {"Kuala Lumpur", COUNTRY_MY, KL, 3.139, 101.687, 480},
    {"Putrajaya", COUNTRY_MY, PUTRAJAYA, 2.926, 101.696, 480},
    {"Shah Alam", COUNTRY_MY, SELANGOR, 3.073, 101.518, 480},
    {"Petaling Jaya", COUNTRY_MY, SELANGOR, 3.107, 101.607, 480},
    {"Johor Bahru", COUNTRY_MY, JOHOR, 1.492, 103.741, 480},
    {"Alor Setar", COUNTRY_MY, KEDAH, 6.121, 100.367, 480},
    {"Kota Bharu", COUNTRY_MY, KELANTAN, 6.125, 102.238, 480},
    {"Melaka", COUNTRY_MY, MELAKA, 2.189, 102.250, 480},
    {"Seremban", COUNTRY_MY, NSEMBILAN, 2.726, 101.938, 480},
    {"Kuantan", COUNTRY_MY, PAHANG, 3.807, 103.326, 480},
    {"Ipoh", COUNTRY_MY, PERAK, 4.597, 101.090, 480},
    {"Kangar", COUNTRY_MY, PERLIS, 6.441, 100.198, 480},
    {"George Town", COUNTRY_MY, PENANG, 5.414, 100.329, 480},
    {"Kota Kinabalu", COUNTRY_MY, SABAH, 5.980, 116.073, 480},
    {"Sandakan", COUNTRY_MY, SABAH, 5.840, 118.117, 480},
    {"Kuching", COUNTRY_MY, SARAWAK, 1.553, 110.359, 480},
    {"Miri", COUNTRY_MY, SARAWAK, 4.399, 113.991, 480},
    {"Kuala Terengganu", COUNTRY_MY, TERENGGANU, 5.330, 103.137, 480},
    {"Labuan", COUNTRY_MY, LABUAN, 5.280, 115.241, 480},
    {"Banda Aceh", COUNTRY_ID, -1, 5.548, 95.323, 420},
    {"Medan", COUNTRY_ID, -1, 3.595, 98.672, 420},
    {"Padang", COUNTRY_ID, -1, -0.947, 100.417, 420},
    {"Pekanbaru", COUNTRY_ID, -1, 0.507, 101.448, 420},
    {"Batam", COUNTRY_ID, -1, 1.130, 104.053, 420},
    {"Jambi", COUNTRY_ID, -1, -1.610, 103.613, 420},
    {"Palembang", COUNTRY_ID, -1, -2.976, 104.775, 420},
    {"Bengkulu", COUNTRY_ID, -1, -3.792, 102.261, 420},
    {"Bandar Lampung", COUNTRY_ID, -1, -5.397, 105.266, 420},
    {"Pangkal Pinang", COUNTRY_ID, -1, -2.129, 106.110, 420},
    {"Jakarta", COUNTRY_ID, -1, -6.208, 106.846, 420},
    {"Bogor", COUNTRY_ID, -1, -6.595, 106.817, 420},
    {"Depok", COUNTRY_ID, -1, -6.402, 106.795, 420},
    {"Tangerang", COUNTRY_ID, -1, -6.178, 106.630, 420},
    {"Bekasi", COUNTRY_ID, -1, -6.238, 106.976, 420},
    {"Serang", COUNTRY_ID, -1, -6.120, 106.150, 420},
    {"Bandung", COUNTRY_ID, -1, -6.917, 107.619, 420},
    {"Semarang", COUNTRY_ID, -1, -6.967, 110.417, 420},
    {"Yogyakarta", COUNTRY_ID, -1, -7.797, 110.371, 420},
    {"Surakarta", COUNTRY_ID, -1, -7.566, 110.817, 420},
    {"Surabaya", COUNTRY_ID, -1, -7.257, 112.752, 420},
    {"Malang", COUNTRY_ID, -1, -7.983, 112.621, 420},
    {"Pontianak", COUNTRY_ID, -1, -0.027, 109.333, 420},
    {"Palangka Raya", COUNTRY_ID, -1, -2.210, 113.920, 420},
    {"Denpasar", COUNTRY_ID, -1, -8.650, 115.217, 480},
    {"Mataram", COUNTRY_ID, -1, -8.583, 116.117, 480},
    {"Kupang", COUNTRY_ID, -1, -10.178, 123.607, 480},
    {"Banjarmasin", COUNTRY_ID, -1, -3.317, 114.590, 480},
    {"Balikpapan", COUNTRY_ID, -1, -1.265, 116.831, 480},
    {"Samarinda", COUNTRY_ID, -1, -0.502, 117.154, 480},
    {"Makassar", COUNTRY_ID, -1, -5.148, 119.432, 480},
    {"Manado", COUNTRY_ID, -1, 1.474, 124.842, 480},
    {"Palu", COUNTRY_ID, -1, -0.900, 119.870, 480},
    {"Kendari", COUNTRY_ID, -1, -3.972, 122.515, 480},
    {"Gorontalo", COUNTRY_ID, -1, 0.543, 123.057, 480},
    {"Ambon", COUNTRY_ID, -1, -3.695, 128.181, 540},
    {"Ternate", COUNTRY_ID, -1, 0.790, 127.384, 540},
    {"Jayapura", COUNTRY_ID, -1, -2.533, 140.717, 540},
    {"Sorong", COUNTRY_ID, -1, -0.876, 131.255, 540},
};
const int CITY_N = sizeof(CITIES) / sizeof(CITIES[0]);

const prayer_method_t PRAYER_METHOD[] = {
    {"JAKIM", N_("Malaysia: Fajr 18\xC2\xB0, Isha 18\xC2\xB0"), 180, 180, 2},
    {"Kemenag", N_("Indonesia: Fajr 20\xC2\xB0, Isha 18\xC2\xB0"), 200, 180, 2},
    {"MUIS", N_("Singapore: Fajr 20\xC2\xB0, Isha 18\xC2\xB0"), 200, 180, 2},
    {"MWL", N_("Muslim World League: Fajr 18\xC2\xB0, Isha 17\xC2\xB0"), 180, 170, 0},
};
const int PRAYER_METHOD_N = sizeof(PRAYER_METHOD) / sizeof(PRAYER_METHOD[0]);

void apply_method(int i) {
    if (i < 0 || i >= PRAYER_METHOD_N) return;
    settings_t *s = svc_settings();
    s->prayer_method = i;
    s->fajr_deg10 = PRAYER_METHOD[i].fajr10;
    s->isha_deg10 = PRAYER_METHOD[i].isha10;
    s->ihtiyat_min = PRAYER_METHOD[i].ihtiyat;
}

void apply_city(int i) {
    if (i < 0 || i >= CITY_N) return;
    settings_t *s = svc_settings();
    const city_t *c = &CITIES[i];
    snprintf(s->city, sizeof s->city, "%s", c->name);
    s->lat = c->lat;
    s->lon = c->lon;
    s->tz_min = c->tz_min;
    s->state = c->state;
    if (s->country != c->country) {
        s->country = c->country;
        apply_method(c->country == COUNTRY_MY ? 0 : 1);
    }
}

bool is_weekend(int y, int m, int d) {
    int w = weekday(y, m, d);   // 0 = Sunday
    const settings_t *s = svc_settings();
    bool fri_sat = s->country == COUNTRY_MY && (s->state == KEDAH || s->state == KELANTAN || s->state == TERENGGANU);
    return fri_sat ? (w == 5 || w == 6) : (w == 0 || w == 6);
}

// ---------- holidays ----------
static bool applies(const holiday_t *h, int country, int state) {
    if (h->country != country) return false;
    if (!h->states) return true;
    return state >= 0 && state < 32 && (h->states >> state & 1);
}

static bool has_year(const holiday_t *t, int n, int country, int y) {
    for (int i = 0; i < n; i++)
        if (t[i].country == country && t[i].y == y) return true;
    return false;
}

// a year neither in the table nor downloaded: the fixed dates + Islamic dates from the tabular Hijri calendar
static int estimated(int y, int m, int d, int country, holiday_t *out, int max) {
    static const struct { int c, m, d; const char *name; } FIXED[] = {
        {COUNTRY_MY, 5, 1, "Hari Pekerja"}, {COUNTRY_MY, 8, 31, "Hari Kebangsaan"},
        {COUNTRY_MY, 9, 16, "Hari Malaysia"}, {COUNTRY_MY, 12, 25, "Hari Krismas"},
        {COUNTRY_ID, 1, 1, "Tahun Baru Masehi"}, {COUNTRY_ID, 5, 1, "Hari Buruh"},
        {COUNTRY_ID, 6, 1, "Hari Lahir Pancasila"}, {COUNTRY_ID, 8, 17, "Hari Kemerdekaan RI"},
        {COUNTRY_ID, 12, 25, "Hari Raya Natal"},
    };
    static const struct { int c, hm, hd; const char *name; } ISLAMIC[] = {
        {COUNTRY_MY, 1, 1, "Awal Muharram"}, {COUNTRY_MY, 3, 12, "Maulidur Rasul"},
        {COUNTRY_MY, 10, 1, "Hari Raya Aidilfitri"}, {COUNTRY_MY, 10, 2, "Hari Raya Aidilfitri (Hari Kedua)"},
        {COUNTRY_MY, 12, 10, "Hari Raya Haji"},
        {COUNTRY_ID, 1, 1, "Tahun Baru Islam"}, {COUNTRY_ID, 3, 12, "Maulid Nabi Muhammad"},
        {COUNTRY_ID, 7, 27, "Isra Mikraj"}, {COUNTRY_ID, 10, 1, "Hari Idul Fitri"},
        {COUNTRY_ID, 10, 2, "Hari Idul Fitri"}, {COUNTRY_ID, 12, 10, "Idul Adha"},
    };
    int n = 0;
    for (unsigned i = 0; i < sizeof FIXED / sizeof FIXED[0] && n < max; i++)
        if (FIXED[i].c == country && FIXED[i].m == m && FIXED[i].d == d) {
            holiday_t *h = &out[n++];
            memset(h, 0, sizeof *h);
            h->y = (uint16_t)y; h->m = (uint8_t)m; h->d = (uint8_t)d; h->country = (uint8_t)country;
            snprintf(h->name, sizeof h->name, "%s", FIXED[i].name);
        }
    hijri_t hj = hijri_from_civil(y, m, d, svc_settings()->hijri_adj);
    for (unsigned i = 0; i < sizeof ISLAMIC / sizeof ISLAMIC[0] && n < max; i++)
        if (ISLAMIC[i].c == country && ISLAMIC[i].hm == hj.m && ISLAMIC[i].hd == hj.d) {
            holiday_t *h = &out[n++];
            memset(h, 0, sizeof *h);
            h->y = (uint16_t)y; h->m = (uint8_t)m; h->d = (uint8_t)d; h->country = (uint8_t)country;
            h->flags = HOL_ESTIMATED;
            snprintf(h->name, sizeof h->name, "%s", ISLAMIC[i].name);
        }
    return n;
}

int holidays_on(int y, int m, int d, holiday_t *out, int max) {
    const settings_t *s = svc_settings();
    int c = s->country, n = 0;
    if (y <= HOLIDAY_LAST_YEAR[c]) {
        for (int i = 0; i < HOLIDAY_N && n < max; i++) {
            const holiday_t *h = &HOLIDAYS[i];
            if (h->y == y && h->m == m && h->d == d && applies(h, c, s->state)) out[n++] = *h;
        }
        return n;
    }
    const holiday_t *x;
    int nx = svc_holidays_extra(&x);
    if (has_year(x, nx, c, y)) {
        for (int i = 0; i < nx && n < max; i++)
            if (x[i].y == y && x[i].m == m && x[i].d == d && applies(&x[i], c, s->state)) out[n++] = x[i];
        return n;
    }
    return estimated(y, m, d, c, out, max);
}

int holidays_next(int y, int m, int d, int days, holiday_t *out, int max) {
    int n = 0;
    int64_t z = days_from_civil(y, m, d);
    for (int k = 0; k < days && n < max; k++) {
        int yy, mm, dd;
        civil_from_days(z + k, &yy, &mm, &dd);
        n += holidays_on(yy, mm, dd, out + n, max - n);
    }
    return n;
}
