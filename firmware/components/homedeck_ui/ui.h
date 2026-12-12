// HomeDeck — UI kit and app registry shared by every screen.
// The screen is a fixed 1024 x 600 landscape panel, so layouts use absolute positions:
// rail (88 px) on the left, content area 936 x 600 on the right, top bar 64 px inside it.
#pragma once
#include "lvgl.h"
#include "core.h"
#include "icons.h"
#include "svc.h"

#define SCR_W 1024
#define SCR_H 600
#define RAIL_W 88
#define BODY_W (SCR_W - RAIL_W)   // 936
#define BAR_H 64
#define PAD 20

// palette (dark, for a screen that stays on all day)
#define C_BG 0x0B0E13
#define C_RAIL 0x0F131A
#define C_CARD 0x161B24
#define C_CARD2 0x1D2430
#define C_LINE 0x2A3240
#define C_TEXT 0xEEF1F5
#define C_MUTED 0x8C96A8
#define C_DIM 0x5B6476
#define C_GOOD 0x3DD68C
#define C_WARN 0xF5B841
#define C_BAD 0xFF5D5D

// one accent colour per app
#define A_HOME 0x6EA8FE
#define A_CLOCK 0xF5B841
#define A_CAL 0xFF7A66
#define A_PRAY 0x2FC48D
#define A_WX 0x4FB3FF
#define A_AIR 0x94D82D
#define A_HOMECTL 0xA78BFA
#define A_TENNIS 0xC8F031
#define A_PHOTO 0xF472B6
#define A_FAMILY 0xFB923C
#define A_QURAN 0x2DD4BF
#define A_FOCUS 0xFB7185
#define A_MARKET 0xE7C35A
#define A_HUB 0xF59E0B
#define A_VOICE 0x38BDF8
#define A_NET 0x34D399
#define A_STATUS 0x94A3B8
#define A_SET 0x9CA3AF
#define A_NIGHT 0xE05252
#define A_SCHOOL 0x818CF8

typedef struct {
    const char *id, *name, *icon, *blurb;
    uint32_t color;
    void (*build)(lv_obj_t *body);   // body = content area below the bar (or whole area if full)
    void (*tick)(void);              // called 4x per second while open
    bool full;                       // no top bar, no rail (Night clock)
    bool rail;                       // has a button in the rail
} app_t;

extern const app_t APP_HOME, APP_CLOCK, APP_CAL, APP_PRAY, APP_WX, APP_HOMECTL, APP_TENNIS,
    APP_PHOTO, APP_FAMILY, APP_QURAN, APP_AIR, APP_SETUP, APP_FOCUS, APP_MARKET, APP_STATUS, APP_SET, APP_NIGHT, APP_APPS, APP_HUB, APP_VOICE, APP_AZAN,
    APP_NET;
extern const app_t *const APPS[];
extern const int APP_COUNT;

void ui_keyboard(const char *title, void (*done)(const char *text, void *user), void *user);  // text entry popup
// with a starting text, a length limit (<= 199) and hidden characters for passwords
void ui_keyboard_ex(const char *title, const char *initial, int max_len, bool secret,
                    void (*done)(const char *text, void *user), void *user);
void photo_show_sources(void);
void night_next_face(void);               // simulator screenshots
void setup_show_step(int step);
void settings_school_picker(void);
void netwatch_view(int view);             // Network watch page: 0 hosts, 1 speed test (simulator screenshots)
void settings_open_section(int section);  // 0 Wi-Fi + phone, 1 location, 2 prayer, 3 display + language, 4 smart home, 5 family + alerts, 6 about
const char *region_name(void);           // "Malaysia, Selangor"
const char *aqi_label(int aqi);
uint32_t aqi_color(int aqi);           // Photo frame: open the Sources panel (simulator screenshots)
// alarm.c: alarms ring on every screen; the Clock app edits them
void alarm_poll(void);                   // shell timer
void alarm_panel(int edit);              // the alarm list (edit -1) or one alarm's editor
int alarm_next(int64_t *in_s);           // first alarm to ring, -1 = none
int64_t alarm_in(const alarm_t *a);      // seconds until it rings, -1 = off
void alarm_time_text(const alarm_t *a, char *b, int n);
void alarm_describe(const alarm_t *a, char *b, int n);
int alarm_set_once(int prayer, int min_or_offset);   // voice: prayer -1 = a fixed time
int alarm_cancel_all(void);
void alarm_stop(void);
void alarm_snooze(void);
bool alarm_ringing(void);
void alarm_ring_now(int i);              // simulator screenshots
void focus_start(int minutes);           // Timer app: start a countdown (used by voice commands)
void voice_answer(const char *said, char *out, int max);
typedef struct { const char *group, *phrase; } voice_cmd_t;
extern const voice_cmd_t VOICE_CMDS[];   // offline English commands (MultiNet id = index)
extern const int VOICE_CMDS_N;
typedef struct { const char *name, *model; } voice_wake_t;
extern const voice_wake_t VOICE_WAKE[];  // offline wake words (WakeNet models in the firmware)
extern const int VOICE_WAKE_N;
void voice_options(int page);            // simulator screenshots: 0 options, 1 command list
void focus_cancel(void);
int focus_left(void);                    // seconds left on the timer, -1 = not running
void ui_start(void);                     // build the shell and open Home
void ui_open(const app_t *app);
void ui_relang(void);                    // after settings.lang changed: redraw everything in that language
const app_t *ui_current(void);
int ui_body_h(void);                     // height of the body of the open app

// widgets
lv_obj_t *ui_box(lv_obj_t *parent, int x, int y, int w, int h);          // transparent, no scroll
lv_obj_t *ui_card(lv_obj_t *parent, int x, int y, int w, int h);         // rounded panel
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *f, uint32_t color, const char *txt);
lv_obj_t *ui_text_at(lv_obj_t *parent, int x, int y, const lv_font_t *f, uint32_t color, const char *txt);
lv_obj_t *ui_icon_at(lv_obj_t *parent, int x, int y, const lv_font_t *f, uint32_t color, const char *glyph);
lv_obj_t *ui_button(lv_obj_t *parent, int x, int y, int w, int h, const char *icon, const char *txt,
                    uint32_t color, lv_event_cb_t cb, void *user);
lv_obj_t *ui_pill(lv_obj_t *parent, int x, int y, const char *txt, uint32_t bg, uint32_t fg);
lv_obj_t *ui_toggle(lv_obj_t *parent, int x, int y, bool on, uint32_t color, lv_event_cb_t cb, void *user);
void ui_set_text(lv_obj_t *label, const char *txt);   // only redraws when the text changed
void ui_sparkline(lv_obj_t *parent, int x, int y, int w, int h, const float *v, int n, uint32_t color);
lv_color_t ui_mix(uint32_t a, uint32_t b, int pct_b);
