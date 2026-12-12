// Alarms: up to ALARM_N, at a fixed time or relative to a prayer time ("30 min before Subuh"), once or on
// chosen weekdays. They ring on any screen (shell timer) with Snooze and Stop; the Clock app edits them,
// voice commands set and stop them.
#include <stdio.h>
#include <string.h>
#include "ui.h"

#define SNOOZE_MIN 9
#define RING_MAX_S 600   // a ringing alarm stops by itself after 10 minutes

// ---------- times ----------
int alarm_min_on(const alarm_t *a, int y, int m, int d) {   // minute of that day it rings, -1 = not that day
    int mins;
    if (a->prayer >= 0 && a->prayer < PR_N) {
        int t[PR_N];
        prayer_times(y, m, d, t);
        mins = t[a->prayer] + a->offset;
    } else mins = a->min;
    if (mins < 0) mins = 0;
    if (mins > 1439) mins = 1439;
    if (a->days && !(a->days & (1 << weekday(y, m, d)))) return -1;
    return mins;
}

// Seconds from now until the alarm rings next (-1 = off). Looks 8 days ahead.
int64_t alarm_in(const alarm_t *a) {
    if (!a->on) return -1;
    dt_t n = now_local();
    int64_t day0 = days_from_civil(n.y, n.m, n.d);
    int now_s = n.h * 3600 + n.mi * 60 + n.s;
    for (int k = 0; k < 8; k++) {
        int y, m, d;
        civil_from_days(day0 + k, &y, &m, &d);
        int at = alarm_min_on(a, y, m, d);
        if (at < 0) continue;
        int64_t s = (int64_t)k * 86400 + at * 60 - now_s;
        if (s > 0) return s;
    }
    return -1;
}

int alarm_next(int64_t *in_s) {   // the alarm that rings first, -1 = none on
    const settings_t *st = svc_settings();
    int best = -1;
    int64_t bs = 0;
    for (int i = 0; i < ALARM_N; i++) {
        int64_t s = alarm_in(&st->alarm[i]);
        if (s > 0 && (best < 0 || s < bs)) { best = i; bs = s; }
    }
    if (in_s) *in_s = bs;
    return best;
}

void alarm_describe(const alarm_t *a, char *b, int n) {   // "Weekdays", "Every day", "Once", "Mon Wed Fri"
    static const char ORDER[7] = {1, 2, 3, 4, 5, 6, 0};
    if (!a->days) { snprintf(b, n, "%s", T("Once")); return; }
    if (a->days == 0x7F) { snprintf(b, n, "%s", T("Every day")); return; }
    if (a->days == 0x3E) { snprintf(b, n, "%s", T("Weekdays")); return; }
    if (a->days == 0x41) { snprintf(b, n, "%s", T("Weekends")); return; }
    b[0] = 0;
    for (int i = 0; i < 7; i++)
        if (a->days & (1 << ORDER[i])) {
            int l = (int)strlen(b);
            snprintf(b + l, n - l, "%s%s", l ? " " : "", WDAY3[(int)ORDER[i]]);
        }
}

void alarm_time_text(const alarm_t *a, char *b, int n) {   // "06:30" or "Subuh - 30 min"
    const settings_t *st = svc_settings();
    if (a->prayer >= 0) {
        if (!a->offset) snprintf(b, n, T("At %s"), PRAYER[a->prayer]);
        else snprintf(b, n, T("%s %c %d min"), PRAYER[a->prayer], a->offset < 0 ? '-' : '+', a->offset < 0 ? -a->offset : a->offset);
    } else fmt_hm(b, a->min, st->h24);
}

// ---------- ringing ----------
static int s_ring = -1;            // alarm ringing now
static int64_t s_ring_since;
static int s_snoozed = -1;         // alarm waiting for its snooze
static int64_t s_snooze_at;
static int64_t s_last_min = -1;    // last minute checked (UTC minutes)
static uint32_t s_last_beep;
static lv_obj_t *s_layer, *s_ring_time;

static void ring_close(void) {
    if (s_layer && lv_obj_is_valid(s_layer)) lv_obj_delete(s_layer);   // another panel may have cleared the layer
    s_layer = NULL;
    svc_azan_play(-1, 0);
}

void alarm_stop(void) {
    if (s_ring < 0 && s_snoozed < 0) return;
    int i = s_ring >= 0 ? s_ring : s_snoozed;
    settings_t *st = svc_settings();
    if (!st->alarm[i].days) { st->alarm[i].on = false; svc_settings_save(); }   // a one-time alarm is done
    s_ring = s_snoozed = -1;
    ring_close();
}

void alarm_snooze(void) {
    if (s_ring < 0) return;
    s_snoozed = s_ring;
    s_snooze_at = svc_now() + SNOOZE_MIN * 60;
    s_ring = -1;
    ring_close();
}

bool alarm_ringing(void) { return s_ring >= 0; }

static void on_stop(lv_event_t *e) { (void)e; alarm_stop(); }
static void on_snooze(lv_event_t *e) { (void)e; alarm_snooze(); }

static void ring_show(void) {
    const settings_t *st = svc_settings();
    const alarm_t *a = &st->alarm[s_ring];
    s_layer = ui_box(lv_layer_top(), 0, 0, SCR_W, SCR_H);
    lv_obj_add_flag(s_layer, LV_OBJ_FLAG_CLICKABLE);   // nothing behind it reacts
    lv_obj_set_style_bg_color(s_layer, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(s_layer, LV_OPA_COVER, 0);
    lv_obj_t *ic = ui_label(s_layer, &icon_64, A_CLOCK, IC_ALARM_CLOCK);
    lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 36);
    s_ring_time = ui_label(s_layer, &font_clock, C_TEXT, "");
    lv_obj_align(s_ring_time, LV_ALIGN_TOP_MID, 0, 104);
    char b[64], when[32];
    alarm_time_text(a, when, sizeof when);
    snprintf(b, sizeof b, "%s", a->label[0] ? T(a->label) : a->prayer >= 0 ? when : T("Alarm"));
    lv_obj_t *l = ui_label(s_layer, &font_xl, A_CLOCK, b);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 290);
    lv_obj_t *sn = ui_button(s_layer, 152, 400, 340, 110, IC_MOON, T("Snooze 9 min"), A_CLOCK, on_snooze, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(sn, 1), &font_l, 0);
    lv_obj_t *sp = ui_button(s_layer, 532, 400, 340, 110, IC_X, T("Stop"), C_BAD, on_stop, NULL);
    lv_obj_set_style_text_font(lv_obj_get_child(sp, 1), &font_l, 0);
    lv_obj_t *hint = ui_label(s_layer, &font_s, C_DIM, T("or say \"stop alarm\" / \"snooze\""));
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -30);
}

static void ring_start(int i) {
    const settings_t *st = svc_settings();
    ring_close();
    s_ring = i;
    s_snoozed = -1;
    s_ring_since = svc_now();
    s_last_beep = 0;
    ring_show();
    if (st->alarm[i].sound == ALARM_AZAN) svc_azan_play(st->azan_file, st->azan_vol);
}

void alarm_ring_now(int i) { ring_start(i); }   // simulator screenshots

// Called 4 times a second from the shell, on every screen.
void alarm_poll(void) {
    const settings_t *st = svc_settings();
    int64_t now = svc_now();
    if (s_ring >= 0) {
        dt_t n = now_local();
        char hm[16];
        fmt_hm(hm, n.h * 60 + n.mi, st->h24);
        if (s_ring_time) ui_set_text(s_ring_time, hm);
        bool azan = st->alarm[s_ring].sound == ALARM_AZAN && svc_azan_progress() >= 0;
        if (!azan && lv_tick_elaps(s_last_beep) > 2500) { svc_beep(1); s_last_beep = lv_tick_get(); }
        if (now - s_ring_since > RING_MAX_S) alarm_stop();
        return;
    }
    if (s_snoozed >= 0 && now >= s_snooze_at) { ring_start(s_snoozed); return; }
    if (!svc_time_valid()) return;
    int64_t minute = now / 60;
    if (minute == s_last_min) return;
    bool first = s_last_min < 0;
    s_last_min = minute;
    if (first) return;   // just started: do not ring for the minute we woke up in
    dt_t n = now_local();
    for (int i = 0; i < ALARM_N; i++) {
        const alarm_t *a = &st->alarm[i];
        if (a->on && alarm_min_on(a, n.y, n.m, n.d) == n.h * 60 + n.mi) { ring_start(i); return; }
    }
}

// Set from a voice command: a one-time alarm (reuses the "Voice" slot, else a free one). -1 = list full.
int alarm_set_once(int prayer, int min_or_offset) {
    settings_t *st = svc_settings();
    int slot = -1;
    for (int i = 0; i < ALARM_N && slot < 0; i++)
        if (!strcmp(st->alarm[i].label, "Voice")) slot = i;
    for (int i = 0; i < ALARM_N && slot < 0; i++)
        if (!st->alarm[i].on && !st->alarm[i].label[0]) slot = i;
    for (int i = 0; i < ALARM_N && slot < 0; i++)
        if (!st->alarm[i].on) slot = i;
    if (slot < 0) return -1;
    alarm_t *a = &st->alarm[slot];
    memset(a, 0, sizeof *a);
    a->on = true;
    a->prayer = (int8_t)prayer;
    if (prayer >= 0) a->offset = (int16_t)min_or_offset;
    else a->min = (int16_t)min_or_offset;
    a->sound = ALARM_CHIME;
    snprintf(a->label, sizeof a->label, "%s", N_("Voice"));   // stored in English, shown through T()
    svc_settings_save();
    return slot;
}

int alarm_cancel_all(void) {   // switches every alarm off; returns how many were on
    settings_t *st = svc_settings();
    int n = 0;
    for (int i = 0; i < ALARM_N; i++)
        if (st->alarm[i].on) { st->alarm[i].on = false; n++; }
    alarm_stop();
    svc_settings_save();
    return n;
}

// ---------- editor (Clock app > Alarms) ----------
static int s_edit = -1;
static void panel(void);

static void close_all(lv_event_t *e) {
    (void)e;
    s_edit = -1;
    lv_obj_clean(lv_layer_top());
    s_layer = NULL;
}
static void redraw(void) {
    lv_obj_clean(lv_layer_top());
    s_layer = NULL;
    panel();
}
static void open_edit(lv_event_t *e) { s_edit = (int)(intptr_t)lv_event_get_user_data(e); redraw(); }
static void back(lv_event_t *e) { (void)e; s_edit = -1; redraw(); }
static void toggle(lv_event_t *e) {
    alarm_t *a = &svc_settings()->alarm[(int)(intptr_t)lv_event_get_user_data(e)];
    a->on = !a->on;
    svc_settings_save();
    redraw();
}
static void add_new(lv_event_t *e) {
    (void)e;
    settings_t *st = svc_settings();
    for (int i = 0; i < ALARM_N; i++) {
        alarm_t *a = &st->alarm[i];
        if (a->on || a->label[0]) continue;   // in use (every alarm made has a label)
        memset(a, 0, sizeof *a);
        a->on = true;
        a->prayer = -1;
        a->min = 6 * 60;
        a->days = 0x3E;
        snprintf(a->label, sizeof a->label, "Alarm");
        svc_settings_save();
        s_edit = i;
        break;
    }
    redraw();
}
static void step(lv_event_t *e) {   // user data = minutes to add (to the time, or to the prayer offset)
    alarm_t *a = &svc_settings()->alarm[s_edit];
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    if (a->prayer >= 0) {
        int o = a->offset + (d == 60 || d == -60 ? d / 6 : d);   // offset moves in 10 / 1 minute steps
        a->offset = (int16_t)(o < -90 ? -90 : o > 90 ? 90 : o);
    } else a->min = (int16_t)(((a->min + d) % 1440 + 1440) % 1440);
    a->on = true;
    svc_settings_save();
    redraw();
}
static void set_mode(lv_event_t *e) {   // -1 fixed time, else the prayer
    alarm_t *a = &svc_settings()->alarm[s_edit];
    a->prayer = (int8_t)(intptr_t)lv_event_get_user_data(e);
    if (a->prayer >= 0 && !a->offset) a->offset = -30;
    svc_settings_save();
    redraw();
}
static void set_days(lv_event_t *e) {   // >= 0x80: a preset (low bits), else one weekday bit to flip
    alarm_t *a = &svc_settings()->alarm[s_edit];
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    if (v & 0x100) a->days = (uint8_t)(v & 0x7F);
    else a->days ^= (uint8_t)v;
    svc_settings_save();
    redraw();
}
static void set_sound(lv_event_t *e) {
    svc_settings()->alarm[s_edit].sound = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    svc_settings_save();
    redraw();
}
static void del(lv_event_t *e) {
    (void)e;
    memset(&svc_settings()->alarm[s_edit], 0, sizeof(alarm_t));   // no label = empty slot
    svc_settings_save();
    s_edit = -1;
    redraw();
}
static void test(lv_event_t *e) { (void)e; int i = s_edit; s_edit = -1; lv_obj_clean(lv_layer_top()); s_layer = NULL; ring_start(i); }

static lv_obj_t *chip(lv_obj_t *p, int x, int y, int w, const char *t, bool on, lv_event_cb_t cb, int v) {
    lv_obj_t *b = ui_button(p, x, y, w, 46, NULL, t, on ? A_CLOCK : C_CARD2, cb, (void *)(intptr_t)v);
    if (on) {   // chosen: solid colour, dark text
        lv_obj_set_style_bg_color(b, lv_color_hex(A_CLOCK), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(0x2A1A04), 0);
    }
    return b;
}

static void edit_view(lv_obj_t *c) {
    const settings_t *st = svc_settings();
    const alarm_t *a = &st->alarm[s_edit];
    ui_button(c, 20, 14, 120, 46, IC_CHEVRON_LEFT, T("Back"), A_CLOCK, back, NULL);
    ui_text_at(c, 160, 22, &font_l, C_TEXT, T("Edit alarm"));
    ui_button(c, 640, 14, 110, 46, IC_BELL, T("Test"), A_CLOCK, test, NULL);
    ui_button(c, 760, 14, 110, 46, IC_TRASH_2, T("Delete"), C_BAD, del, NULL);
    // when: fixed time or around a prayer
    ui_text_at(c, 24, 78, &font_s, C_MUTED, T("WHEN"));
    chip(c, 24, 102, 150, T("Fixed time"), a->prayer < 0, set_mode, -1);
    static const int P[5] = {PR_FAJR, PR_DHUHR, PR_ASR, PR_MAGHRIB, PR_ISHA};
    for (int i = 0; i < 5; i++) chip(c, 184 + i * 132, 102, 124, PRAYER[P[i]], a->prayer == P[i], set_mode, P[i]);
    char b[48];
    alarm_time_text(a, b, sizeof b);
    lv_obj_t *big = ui_label(c, &font_num, C_TEXT, a->prayer >= 0 ? "" : b);
    lv_obj_set_pos(big, 330, 164);
    char next[48] = "";   // when it rings next
    int64_t in = alarm_in(a);
    if (in > 0) {
        dt_t n = now_local(), at;
        dt_local(svc_now() + in, st->tz_min, &at);
        char hm[16];
        fmt_hm(hm, at.h * 60 + at.mi, st->h24);
        int64_t dd = days_from_civil(at.y, at.m, at.d) - days_from_civil(n.y, n.m, n.d);
        snprintf(next, sizeof next, T("next: %s %s"), dd == 0 ? T("today") : dd == 1 ? T("tomorrow") : WDAY[at.wday], hm);
    }
    if (a->prayer < 0 && next[0]) {
        lv_obj_t *t2 = ui_text_at(c, 0, 258, &font_s, C_MUTED, next);
        lv_obj_set_width(t2, 900);
        lv_obj_set_style_text_align(t2, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (a->prayer >= 0) {   // "30 min before Subuh", next: tomorrow 05:36
        snprintf(b, sizeof b, a->offset < 0 ? T("%d min before %s") : T("%d min after %s"), a->offset < 0 ? -a->offset : a->offset,
                 PRAYER[a->prayer]);
        const char *what = a->offset ? b : PRAYER[a->prayer];   // a smaller font when it would reach the buttons
        lv_obj_t *t = ui_text_at(c, 0, 180, strlen(what) > 17 ? &font_l : &font_xl, C_TEXT, what);
        lv_obj_set_width(t, 900);
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *t2 = ui_text_at(c, 0, 226, &font_m, C_MUTED, next);
        lv_obj_set_width(t2, 900);
        lv_obj_set_style_text_align(t2, LV_TEXT_ALIGN_CENTER, 0);
    }
    ui_button(c, 24, 176, 120, 64, IC_MINUS, a->prayer >= 0 ? "10" : T("1 h"), A_CLOCK, step, (void *)(intptr_t)-60);
    ui_button(c, 154, 176, 120, 64, IC_MINUS, a->prayer >= 0 ? "1" : "5", A_CLOCK, step, (void *)(intptr_t)(a->prayer >= 0 ? -1 : -5));
    ui_button(c, 630, 176, 120, 64, IC_PLUS, a->prayer >= 0 ? "1" : "5", A_CLOCK, step, (void *)(intptr_t)(a->prayer >= 0 ? 1 : 5));
    ui_button(c, 760, 176, 120, 64, IC_PLUS, a->prayer >= 0 ? "10" : T("1 h"), A_CLOCK, step, (void *)(intptr_t)60);
    // days
    ui_text_at(c, 24, 270, &font_s, C_MUTED, T("REPEAT"));
    static const struct { const char *t; int v; } PRE[4] = {{N_("Once"), 0}, {N_("Every day"), 0x7F}, {N_("Weekdays"), 0x3E}, {N_("Weekends"), 0x41}};
    for (int i = 0; i < 4; i++) chip(c, 24 + i * 140, 294, 132, T(PRE[i].t), a->days == PRE[i].v, set_days, 0x100 | PRE[i].v);
    static const char ORDER[7] = {1, 2, 3, 4, 5, 6, 0};
    for (int i = 0; i < 7; i++)
        chip(c, 24 + i * 122, 350, 114, WDAY3[(int)ORDER[i]], (a->days >> ORDER[i]) & 1, set_days, 1 << ORDER[i]);
    // sound
    ui_text_at(c, 24, 414, &font_s, C_MUTED, T("SOUND"));
    chip(c, 24, 438, 180, T("Chime"), a->sound == ALARM_CHIME, set_sound, ALARM_CHIME);
    chip(c, 214, 438, 180, "Azan", a->sound == ALARM_AZAN, set_sound, ALARM_AZAN);
    ui_text_at(c, 410, 450, &font_s, C_DIM, a->sound == ALARM_AZAN ? T("the recording chosen in Azan, its volume") : T("a chime every few seconds"));
}

static void list_view(lv_obj_t *c) {
    const settings_t *st = svc_settings();
    ui_text_at(c, 24, 22, &font_l, C_TEXT, T("Alarms"));
    ui_button(c, 640, 14, 120, 46, IC_PLUS, T("Add"), A_CLOCK, add_new, NULL);
    ui_button(c, 770, 14, 100, 46, IC_CHECK, T("Done"), A_PRAY, close_all, NULL);
    int y = 76, shown = 0;
    for (int i = 0; i < ALARM_N; i++) {
        const alarm_t *a = &st->alarm[i];
        if (!a->on && !a->label[0]) continue;   // empty slot
        lv_obj_t *r = ui_box(c, 20, y, 852, 70);
        lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(r, 12, 0);
        lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(r, lv_color_hex(C_CARD2), 0);
        lv_obj_add_event_cb(r, open_edit, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        char b[48], d[40];
        alarm_time_text(a, b, sizeof b);
        ui_text_at(r, 18, 12, &font_xl, a->on ? C_TEXT : C_DIM, b);
        alarm_describe(a, d, sizeof d);
        int64_t in = alarm_in(a);
        char line[96];
        if (in > 0) snprintf(line, sizeof line, T("%s  \xC2\xB7  %s  \xC2\xB7  in %dh %02dm"), a->label[0] ? T(a->label) : T("Alarm"), d,
                             (int)(in / 3600), (int)(in / 60 % 60));
        else snprintf(line, sizeof line, "%s  \xC2\xB7  %s", a->label[0] ? T(a->label) : T("Alarm"), d);
        ui_text_at(r, 330, 24, &font_m, C_MUTED, line);
        ui_toggle(r, 772, 18, a->on, A_CLOCK, toggle, (void *)(intptr_t)i);
        y += 78;
        shown++;
    }
    if (!shown) ui_text_at(c, 24, 90, &font_m, C_MUTED, T("No alarms yet. Tap Add, or say \"set alarm for six thirty\"."));
}

static void panel(void) {
    lv_obj_t *top = lv_layer_top();
    lv_obj_t *dim = ui_box(top, 0, 0, SCR_W, SCR_H);
    lv_obj_add_flag(dim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(dim, close_all, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(dim, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(dim, LV_OPA_60, 0);
    lv_obj_t *c = ui_card(top, 62, 30, 900, 540);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);   // taps on the card do not close it
    if (s_edit >= 0) edit_view(c);
    else list_view(c);
}

void alarm_panel(int edit) { s_edit = edit; lv_obj_clean(lv_layer_top()); s_layer = NULL; panel(); }
