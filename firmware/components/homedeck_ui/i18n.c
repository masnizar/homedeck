// HomeDeck — screen language. English is the base: every text in the sources is English and T() swaps in
// the Bahasa Indonesia line from lang_id.c (tools/make_lang.py) when that language is chosen. A text
// without a translation stays English. Day, month and prayer names are tables that i18n_apply() swaps.
#include "core.h"
#include <string.h>

extern const tr_t TR_ID[];
extern const int TR_ID_N;

static int s_lang = LANG_EN;

static const char *const EN_MONTH[12] = {"January", "February", "March", "April", "May", "June", "July",
                                         "August", "September", "October", "November", "December"};
static const char *const EN_MONTH3[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *const EN_WDAY[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *const EN_WDAY3[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *const EN_HMONTH[12] = {"Muharram", "Safar", "Rabiulawal", "Rabiulakhir", "Jamadilawal",
                                          "Jamadilakhir", "Rejab", "Syaaban", "Ramadan", "Syawal",
                                          "Zulkaedah", "Zulhijjah"};
static const char *const EN_PRAYER[PR_N] = {"Subuh", "Syuruk", "Zohor", "Asar", "Maghrib", "Isyak"};

static const char *const ID_MONTH[12] = {"Januari", "Februari", "Maret", "April", "Mei", "Juni", "Juli",
                                         "Agustus", "September", "Oktober", "November", "Desember"};
static const char *const ID_MONTH3[12] = {"Jan", "Feb", "Mar", "Apr", "Mei", "Jun",
                                          "Jul", "Agu", "Sep", "Okt", "Nov", "Des"};
static const char *const ID_WDAY[7] = {"Minggu", "Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu"};
static const char *const ID_WDAY3[7] = {"Min", "Sen", "Sel", "Rab", "Kam", "Jum", "Sab"};
static const char *const ID_HMONTH[12] = {"Muharram", "Safar", "Rabiul Awal", "Rabiul Akhir", "Jumadil Awal",
                                          "Jumadil Akhir", "Rajab", "Syaban", "Ramadan", "Syawal",
                                          "Dzulkaidah", "Dzulhijjah"};
static const char *const ID_PRAYER[PR_N] = {"Subuh", "Terbit", "Dzuhur", "Ashar", "Maghrib", "Isya"};

static void load(const char **to, const char *const *from, int n) {
    for (int i = 0; i < n; i++) to[i] = from[i];
}

void i18n_apply(int lang) {
    s_lang = lang == LANG_ID ? LANG_ID : LANG_EN;
    bool id = s_lang == LANG_ID;
    load(MONTH, id ? ID_MONTH : EN_MONTH, 12);
    load(MONTH3, id ? ID_MONTH3 : EN_MONTH3, 12);
    load(WDAY, id ? ID_WDAY : EN_WDAY, 7);
    load(WDAY3, id ? ID_WDAY3 : EN_WDAY3, 7);
    load(HMONTH, id ? ID_HMONTH : EN_HMONTH, 12);
    load(PRAYER, id ? ID_PRAYER : EN_PRAYER, PR_N);
}

int i18n_lang(void) { return s_lang; }

const char *T(const char *en) {
    if (s_lang == LANG_EN || !en || !en[0]) return en;
    int lo = 0, hi = TR_ID_N - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2, c = strcmp(en, TR_ID[mid].en);
        if (!c) return TR_ID[mid].id;
        if (c < 0) hi = mid - 1;
        else lo = mid + 1;
    }
    return en;
}
