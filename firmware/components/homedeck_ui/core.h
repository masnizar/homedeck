// HomeDeck — portable calculations: local time, Hijri date, prayer times, qibla, holidays.
// Plain C with no platform calls, so the simulator and the device give the same answers.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int y, m, d;          // 1-based month and day
    int h, mi, s;
    int wday;             // 0 = Sunday
    int yday;             // 0-based
} dt_t;

int64_t days_from_civil(int y, int m, int d);
void civil_from_days(int64_t z, int *y, int *m, int *d);
void dt_local(int64_t utc, int tz_min, dt_t *out);   // UTC seconds -> local date/time
dt_t now_local(void);                                // svc_now() in the settings time zone
int days_in_month(int y, int m);
int weekday(int y, int m, int d);                    // 0 = Sunday

// Screen language (i18n.c). The name tables below follow it; T() translates one English text.
enum { LANG_EN, LANG_ID, LANG_N };
typedef struct { const char *en, *id; } tr_t;
const char *T(const char *en);           // the text in the screen language (English if not translated)
#define N_(s) (s)                        // marks an English text in a table; T() is applied where it is shown
void i18n_apply(int lang);               // LANG_*: also swaps MONTH, WDAY, HMONTH and PRAYER
int i18n_lang(void);

extern const char *MONTH[12];      // "January"
extern const char *MONTH3[12];     // "Jan"
extern const char *WDAY[7];        // "Sunday"
extern const char *WDAY3[7];       // "Sun"

// Hijri (tabular / Kuwaiti algorithm, shifted by settings.hijri_adj days)
typedef struct { int y, m, d; } hijri_t;
hijri_t hijri_from_civil(int y, int m, int d, int adj);
extern const char *HMONTH[12];     // Malay spelling (Indonesian in LANG_ID): "Muharram", "Safar", ...

// Prayer times in local minutes after midnight; -1 = does not happen
enum { PR_FAJR, PR_SUNRISE, PR_DHUHR, PR_ASR, PR_MAGHRIB, PR_ISHA, PR_N };
#define IMSAK_BEFORE_MIN 10   // imsak (stop eating before a fast) = Subuh minus 10 minutes (JAKIM, Kemenag)
extern const char *PRAYER[PR_N];   // "Subuh", "Syuruk", "Zohor", "Asar", "Maghrib", "Isyak"
void prayer_times(int y, int m, int d, int out[PR_N]);     // uses the settings
typedef struct { int idx; int at_min; int64_t secs_left; bool tomorrow; } next_prayer_t;
next_prayer_t next_prayer(void);                            // skips sunrise
int current_prayer(const int t[PR_N], int now_min);         // last prayer begun, -1 before Fajr
double qibla_bearing(double lat, double lon);               // degrees from true north

// ---------- countries, states, cities, prayer methods ----------
extern const char *const COUNTRY[2];          // "Malaysia", "Indonesia"
extern const char *const MY_STATE[16];        // same order as the state bits in holidays_data.c
typedef struct { const char *name; int country, state; double lat, lon; int tz_min; } city_t;
extern const city_t CITIES[];
extern const int CITY_N;
typedef struct { const char *name, *note; int fajr10, isha10, ihtiyat; } prayer_method_t;
extern const prayer_method_t PRAYER_METHOD[];
extern const int PRAYER_METHOD_N;
void apply_city(int city_index);              // location, time zone, state, method default
void apply_method(int method_index);
bool is_weekend(int y, int m, int d);         // by country and Malaysian state (Kedah, Kelantan, Terengganu: Fri-Sat)

// ---------- public holidays ----------
enum { HOL_TENTATIVE = 1, HOL_JOINT = 2, HOL_REPLACEMENT = 4, HOL_ESTIMATED = 8 };
typedef struct holiday {
    uint16_t y;
    uint8_t m, d, country, flags;
    uint32_t states;                          // Malaysia: state bits, 0 = whole country
    char name[48];
} holiday_t;
extern const holiday_t HOLIDAYS[];            // holidays_data.c (tools/make_holidays.py)
extern const int HOLIDAY_N;
extern const int HOLIDAY_LAST_YEAR[2];
// holidays on a day for the chosen country + state (built-in table, downloaded years, else estimated)
int holidays_on(int y, int m, int d, holiday_t *out, int max);
int holidays_next(int y, int m, int d, int days, holiday_t *out, int max);   // from that day, sorted

// ---------- school holidays (school.c) ----------
enum { SB_BREAK, SB_HALF, SB_LONG, SB_DAY };   // term break, half term, long holiday, single closure day
enum { SB_TENTATIVE = 1 };                       // end not published yet
typedef struct {
    uint32_t from, to;                           // yyyymmdd, both included
    uint8_t kind, flags;
    char name[32];
} sbreak_t;
typedef struct {
    const char *id, *name, *short_name, *place, *note, *year;
    uint8_t country;
    const sbreak_t *br;
    int n;
} school_t;
extern const school_t SCHOOLS_BUILTIN[];   // school_data.c, made from data/schools.json
extern const int SCHOOLS_BUILTIN_N;
extern const char SCHOOLS_BUILTIN_DATE[];
#define SCHOOL_OWN "own"                     // the family's own list (phone page)
int svc_schools_download(const school_t **out);  // device: last schools.json from GitHub (0 = none)
const char *svc_schools_updated(void);           // its "updated" date, NULL = none (built-in list)
int school_list(const school_t **out);       // downloaded copy if there is one, else built in
const school_t *school_find(const char *id);
int school_parse(const char *text, sbreak_t *out, int max);   // "2027-03-20 2027-04-04 Easter" per line
// slot = 0..school_count()-1, the schools chosen in Settings
#define SCHOOL_SLOTS 3
int school_count(void);
uint32_t school_color(int slot);
int school_breaks(int slot, const sbreak_t **out);
const char *school_name(int slot);
const char *school_short(int slot);
bool school_on(int slot, int y, int m, int d, sbreak_t *out);
int school_next(int slot, int y, int m, int d, sbreak_t *out);   // 0 = on now, n = starts in n days, -1 = none
int school_days_left(const sbreak_t *b, int y, int m, int d);

// WMO weather code -> short text and icon glyph
const char *wmo_text(int code);
const char *wmo_icon(int code, bool night);

// formatting
void fmt_hm(char *buf, int min_of_day, bool h24);           // "13:05" or "1:05 PM"
void fmt_countdown(char *buf, int64_t secs);                // "1h 12m" / "12m 30s"
