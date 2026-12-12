// School holidays: the schools in data/schools.json (built in as school_data.c, and downloaded again from
// GitHub once a week by the device, so a new school year arrives without new firmware), or the family's
// own list typed on the phone page. Up to SCHOOL_SLOTS schools at once, chosen by id in Settings.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "svc.h"

int school_list(const school_t **out) {   // the downloaded list when there is one, else the built-in one
    int n = svc_schools_download(out);
    if (n > 0) return n;
    *out = SCHOOLS_BUILTIN;
    return SCHOOLS_BUILTIN_N;
}

// ---------- the family's own list: one break per line, "2027-03-20 2027-04-04 Easter" or "2027-02-05 Closed" ----------
static int ymd_of(const char *s) {
    int y, m, d;
    if (sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3 || y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    return y * 10000 + m * 100 + d;
}

int school_parse(const char *text, sbreak_t *out, int max) {
    int n = 0;
    while (text && *text && n < max) {
        const char *e = strchr(text, '\n');
        int len = e ? (int)(e - text) : (int)strlen(text);
        char line[96];
        snprintf(line, sizeof line, "%.*s", len < 95 ? len : 95, text);
        text = e ? e + 1 : NULL;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        int a = ymd_of(p);
        if (!a) continue;
        p += 10;
        while (*p == ' ' || *p == '\t' || *p == '-') p++;
        int b = ymd_of(p);
        if (b) { p += 10; while (*p == ' ' || *p == '\t') p++; }
        else b = a;
        if (b < a) { int t = a; a = b; b = t; }
        sbreak_t *s = &out[n++];
        memset(s, 0, sizeof *s);
        s->from = a;
        s->to = b;
        s->kind = a == b ? SB_DAY : SB_BREAK;
        snprintf(s->name, sizeof s->name, "%s", *p ? p : T("School holiday"));
        for (int k = (int)strlen(s->name); k && (s->name[k - 1] == '\r' || s->name[k - 1] == ' '); k--) s->name[k - 1] = 0;
    }
    return n;
}

// ---------- lookups for the screens ----------
static const uint32_t COLORS[SCHOOL_SLOTS] = {0x818CF8, 0x2DD4BF, 0xF472B6};
static sbreak_t s_custom[24];

int school_count(void) {
    int n = 0;
    for (int i = 0; i < SCHOOL_SLOTS; i++)
        if (svc_settings()->school[i][0]) n++;
    return n;
}

static const char *id_of(int slot) {   // the slot-th chosen school id (empty slots skipped)
    for (int i = 0, k = 0; i < SCHOOL_SLOTS; i++) {
        const char *v = svc_settings()->school[i];
        if (!v[0]) continue;
        if (k++ == slot) return v;
    }
    return "";
}

const school_t *school_find(const char *id) {
    const school_t *l;
    int n = school_list(&l);
    for (int i = 0; i < n; i++)
        if (!strcmp(l[i].id, id)) return &l[i];
    return NULL;
}

uint32_t school_color(int slot) { return COLORS[slot % SCHOOL_SLOTS]; }

int school_breaks(int slot, const sbreak_t **out) {
    const char *id = id_of(slot);
    if (!strcmp(id, SCHOOL_OWN)) {
        *out = s_custom;
        return school_parse(svc_school_text(), s_custom, 24);
    }
    const school_t *s = school_find(id);
    *out = s ? s->br : NULL;
    return s ? s->n : 0;
}

const char *school_name(int slot) {
    const char *id = id_of(slot);
    if (!strcmp(id, SCHOOL_OWN)) return T("Own school dates");
    const school_t *s = school_find(id);
    return s ? s->name : id;   // a school no longer in the list keeps its id as name
}

const char *school_short(int slot) {
    const char *id = id_of(slot);
    if (!strcmp(id, SCHOOL_OWN)) return T("Own dates");
    const school_t *s = school_find(id);
    return s ? s->short_name : id;
}

bool school_on(int slot, int y, int m, int d, sbreak_t *out) {
    const sbreak_t *b;
    int n = school_breaks(slot, &b);
    uint32_t v = y * 10000 + m * 100 + d;
    for (int i = 0; i < n; i++)
        if (v >= b[i].from && v <= b[i].to) { if (out) *out = b[i]; return true; }
    return false;
}

static int64_t days_of(uint32_t v) { return days_from_civil(v / 10000, v / 100 % 100, v % 100); }

// The break going on today (0) or the next one to start (days until it). -1 = none known: the school's
// next calendar is not out (or not in the list) yet.
int school_next(int slot, int y, int m, int d, sbreak_t *out) {
    const sbreak_t *b;
    int n = school_breaks(slot, &b), best = -1;
    uint32_t v = y * 10000 + m * 100 + d;
    int64_t today = days_from_civil(y, m, d);
    for (int i = 0; i < n; i++) {
        if (b[i].to < v || b[i].kind == SB_DAY) continue;   // single closure days are not "the next holiday"
        int left = b[i].from <= v ? 0 : (int)(days_of(b[i].from) - today);
        if (best < 0 || left < best) { best = left; *out = b[i]; }
    }
    return best;
}

int school_days_left(const sbreak_t *b, int y, int m, int d) {   // days until it ends (0 = last day today)
    return (int)(days_of(b->to) - days_from_civil(y, m, d));
}
