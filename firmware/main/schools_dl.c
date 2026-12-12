// School holidays from GitHub: the device downloads schools.json once a week (CONFIG_HOMEDECK_SCHOOLS_URL),
// so a new school year arrives without new firmware. A monthly job in the repo (tools/school_watch.py)
// reads the schools' own calendars and proposes changes as a pull request; a person merges them.
//
// The list is used only when it is valid and at least as new as the one built into the firmware
// (school_data.c). A copy goes to the SD card (if there is one) so it is there again after a restart.
// Two buffers: the screen keeps reading one while the other is filled.
//
// The parser has no ESP-IDF parts, so it can be tested on a PC (SCHOOLS_HOST_TEST).
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "core.h"
#include "svc.h"

#define MAX_SC 48
#define MAX_SB 800
#define POOL (24 * 1024)
typedef struct {
    school_t s[MAX_SC];
    sbreak_t b[MAX_SB];
    char pool[POOL];
    int ns, nb, np;
    char updated[11];
} sdb_t;

static const char *keep(sdb_t *d, const char *v) {   // copy a string into the pool ("" when it does not fit)
    if (!v) v = "";
    int n = (int)strlen(v) + 1;
    if (d->np + n > POOL) return "";
    char *o = d->pool + d->np;
    memcpy(o, v, n);
    d->np += n;
    return o;
}

static const char *str(const cJSON *o, const char *k) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

static uint32_t ymd(const char *s) {   // "2026-12-19" -> 20261219, 0 = not a date
    int y, m, d;
    if (!s || sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3 || y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    return (uint32_t)(y * 10000 + m * 100 + d);
}

// Returns the number of schools, or -1 when the file is not one we can use (then nothing is kept).
static int schools_parse(const char *json, sdb_t *d) {
    memset(d, 0, sizeof *d);
    cJSON *root = cJSON_Parse(json);
    if (!root) return -1;
    int ok = -1;
    const cJSON *fmt = cJSON_GetObjectItemCaseSensitive(root, "format");
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "schools");
    const char *upd = str(root, "updated");
    if (!cJSON_IsNumber(fmt) || fmt->valueint != 1 || !cJSON_IsArray(list) || !ymd(upd)) goto out;
    snprintf(d->updated, sizeof d->updated, "%s", upd);
    const cJSON *sc;
    cJSON_ArrayForEach(sc, list) {
        const char *id = str(sc, "id"), *name = str(sc, "name"), *cty = str(sc, "country");
        const cJSON *br = cJSON_GetObjectItemCaseSensitive(sc, "breaks");
        if (!id || !id[0] || strlen(id) > 11 || !strcmp(id, SCHOOL_OWN) || !name || !cty || !cJSON_IsArray(br)) continue;
        if (d->ns >= MAX_SC) break;
        school_t *s = &d->s[d->ns];
        s->id = keep(d, id);
        s->name = keep(d, name);
        s->short_name = keep(d, str(sc, "short") ? str(sc, "short") : name);
        s->place = keep(d, str(sc, "place"));
        s->note = keep(d, str(sc, "note"));
        s->year = keep(d, str(sc, "year"));
        s->country = !strcmp(cty, "ID") ? COUNTRY_ID : COUNTRY_MY;
        s->br = &d->b[d->nb];
        const cJSON *b;
        cJSON_ArrayForEach(b, br) {
            if (d->nb >= MAX_SB) break;
            uint32_t from = ymd(str(b, "from")), to = ymd(str(b, "to"));
            const char *kind = str(b, "kind"), *bn = str(b, "name");
            if (!from || !to || !bn) continue;
            if (to < from) { uint32_t t = from; from = to; to = t; }
            sbreak_t *o = &d->b[d->nb];
            o->from = from;
            o->to = to;
            o->kind = !kind ? SB_BREAK : !strcmp(kind, "half") ? SB_HALF : !strcmp(kind, "long") ? SB_LONG
                    : !strcmp(kind, "day") ? SB_DAY : SB_BREAK;
            o->flags = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(b, "tentative")) ? SB_TENTATIVE : 0;
            snprintf(o->name, sizeof o->name, "%s", bn);
            d->nb++;
            s->n++;
        }
        d->ns++;
    }
    if (d->ns > 0 && d->np < POOL) ok = d->ns;
out:
    cJSON_Delete(root);
    return ok;
}

#ifndef SCHOOLS_HOST_TEST
#include <sys/stat.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "device.h"
#include "sdkconfig.h"
static const char *TAG = "schools";
#define CACHE "/sdcard/homedeck/schools.json"

static sdb_t *s_db[2];
static volatile int s_cur = -1;

int svc_schools_download(const school_t **out) {
    int c = s_cur;
    *out = c < 0 ? NULL : s_db[c]->s;
    return c < 0 ? 0 : s_db[c]->ns;
}

const char *svc_schools_updated(void) { int c = s_cur; return c < 0 ? NULL : s_db[c]->updated; }

static bool take(const char *json, const char *from) {   // parse into the free buffer, then switch to it
    int nb = s_cur == 0 ? 1 : 0;
    if (!s_db[nb]) s_db[nb] = heap_caps_malloc(sizeof(sdb_t), MALLOC_CAP_SPIRAM);
    if (!s_db[nb]) return false;
    int n = schools_parse(json, s_db[nb]);
    if (n <= 0) { ESP_LOGW(TAG, "%s: not a usable schools.json", from); return false; }
    if (strcmp(s_db[nb]->updated, SCHOOLS_BUILTIN_DATE) < 0) {   // older than the firmware's own list
        ESP_LOGI(TAG, "%s: %s is older than the built-in %s, not used", from, s_db[nb]->updated, SCHOOLS_BUILTIN_DATE);
        return true;   // not an error: nothing to fetch again soon
    }
    s_cur = nb;
    ESP_LOGI(TAG, "%s: %d schools, %d breaks (updated %s)", from, n, s_db[nb]->nb, s_db[nb]->updated);
    return true;
}

void schools_load_cache(void) {   // at start, before the network is up
    FILE *f = fopen(CACHE, "rb");
    if (!f) return;
    char *buf = heap_caps_malloc(256 * 1024, MALLOC_CAP_SPIRAM);
    size_t n = buf ? fread(buf, 1, 256 * 1024 - 1, f) : 0;
    fclose(f);
    if (buf) { buf[n] = 0; take(buf, "SD card"); free(buf); }
}

// Returns true when there is nothing to fetch again soon (got it, or no URL set).
bool schools_fetch(void) {
    const char *url = CONFIG_HOMEDECK_SCHOOLS_URL;
    if (!url[0]) return true;
    body_t b;
    int st = net_http(NULL, url, NULL, NULL, NULL, &b, 256 * 1024);
    bool ok = st == 200 && take(b.buf, "download");
    if (st != 200) ESP_LOGW(TAG, "download: HTTP %d", st);
    if (ok && s_cur >= 0) {   // keep a copy for the next start
        mkdir("/sdcard/homedeck", 0775);
        FILE *f = fopen(CACHE, "wb");
        if (f) { fwrite(b.buf, 1, b.len, f); fclose(f); }
    }
    free(b.buf);
    return ok;
}
#endif
