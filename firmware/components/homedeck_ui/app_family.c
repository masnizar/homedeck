// Family board — notes for each other, today's chores with who does them, and the shopping list.
// Tap an item to tick it, "+" writes a new one with the on-screen keyboard, the bin clears ticked items.
#include <stdio.h>
#include <string.h>
#include "ui.h"

#define MAXF 48
#define MAXMEM 6
static char s_mem[MAXMEM][16];
static uint32_t s_memc[MAXMEM];
static int s_nmem, s_who;
static lv_obj_t *s_col[3], *s_cnt[3], *s_chips[MAXMEM];
static const char *COL_NAME[3] = {N_("Notes"), N_("Chores today"), N_("Shopping list")};
static const char *COL_ICON[3] = {IC_STICKY_NOTE, IC_LIST_CHECKS, IC_SHOPPING_CART};

static void fill(void);

static uint32_t who_color(int who) { return who >= 0 && who < s_nmem ? s_memc[who] : A_FAMILY; }
static const char *who_name(int who) { return who >= 0 && who < s_nmem ? s_mem[who] : T("Everyone"); }

static void ago(char *b, int n, int64_t when) {
    int64_t d = svc_now() - when;
    if (d < 120) snprintf(b, n, "%s", T("just now"));
    else if (d < 3600) snprintf(b, n, T("%d min ago"), (int)(d / 60));
    else if (d < 86400) snprintf(b, n, T("%d h ago"), (int)(d / 3600));
    else snprintf(b, n, T("%d d ago"), (int)(d / 86400));
}

static void item_click(lv_event_t *e) {
    svc_family_toggle((int)(intptr_t)lv_event_get_user_data(e));
    fill();
}

static void added(const char *text, void *user) {
    svc_family_add((int)(intptr_t)user, text, s_who);
    fill();
}

static void add_click(lv_event_t *e) {
    int k = (int)(intptr_t)lv_event_get_user_data(e);
    static const char *t[3] = {N_("New note"), N_("New chore"), N_("Add to the shopping list")};
    char b[64];
    snprintf(b, sizeof b, T("%s  \xC2\xB7  from %s"), T(t[k]), who_name(s_who));
    ui_keyboard(b, added, (void *)(intptr_t)k);
}

static void clear_click(lv_event_t *e) {
    svc_family_clear((int)(intptr_t)lv_event_get_user_data(e));
    fill();
}

static void who_click(lv_event_t *e) {
    s_who = (int)(intptr_t)lv_event_get_user_data(e);
    fill();
}

static lv_obj_t *avatar(lv_obj_t *p, int x, int y, int size, int who) {
    lv_obj_t *a = ui_box(p, x, y, size, size);
    lv_obj_set_style_radius(a, size / 2, 0);
    lv_obj_set_style_bg_opa(a, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(a, ui_mix(C_CARD, who_color(who), 75), 0);
    char in[2] = {who >= 0 && who < s_nmem ? s_mem[who][0] : '*', 0};
    lv_obj_center(ui_label(a, size >= 34 ? &font_m : &font_s, 0x0B0E13, in));
    return a;
}

static void note(lv_obj_t *col, int idx, const fam_item_t *it) {
    lv_obj_t *c = ui_box(col, 0, 0, 256, LV_SIZE_CONTENT);
    lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(c, 14, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, ui_mix(C_CARD2, who_color(it->who), it->done ? 6 : 22), 0);
    lv_obj_set_style_pad_all(c, 14, 0);
    lv_obj_set_style_pad_bottom(c, 40, 0);
    lv_obj_t *t = ui_label(c, &font_m, it->done ? C_DIM : C_TEXT, it->text);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(t, 228);
    char b[48], a[24];
    ago(a, sizeof a, it->when);
    snprintf(b, sizeof b, "%s  \xC2\xB7  %s", who_name(it->who), a);
    lv_obj_t *f = ui_label(c, &font_s, it->done ? C_DIM : who_color(it->who), b);
    lv_obj_align(f, LV_ALIGN_BOTTOM_LEFT, 0, 28);
    lv_obj_add_event_cb(c, item_click, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
}

static void line(lv_obj_t *col, int idx, const fam_item_t *it, bool chore) {
    lv_obj_t *r = ui_box(col, 0, 0, 256, 52);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(r, 12, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(C_CARD2), 0);
    lv_obj_set_style_bg_color(r, ui_mix(C_CARD2, A_FAMILY, 25), LV_STATE_PRESSED);
    ui_icon_at(r, 12, 14, &icon_22, it->done ? C_GOOD : C_DIM, it->done ? IC_SQUARE_CHECK : IC_SQUARE);
    lv_obj_t *t = ui_text_at(r, 46, 14, &font_m, it->done ? C_DIM : C_TEXT, it->text);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(t, chore ? 160 : 198, 26);
    if (it->done) lv_obj_set_style_text_decor(t, LV_TEXT_DECOR_STRIKETHROUGH, 0);
    if (chore) avatar(r, 214, 11, 30, it->who);
    lv_obj_add_event_cb(r, item_click, LV_EVENT_CLICKED, (void *)(intptr_t)idx);
}

static uint32_t s_hash;

static uint32_t hash_of(const fam_item_t *it, int n) {
    uint32_t h = (uint32_t)n * 2654435761u;
    for (int i = 0; i < n; i++) h = h * 31 + (uint32_t)it[i].when + it[i].done * 7 + it[i].kind;
    return h;
}

static void fill(void) {
    static fam_item_t it[MAXF];
    int n = svc_family(it, MAXF);
    s_hash = hash_of(it, n);
    int open[3] = {0}, total[3] = {0};
    for (int k = 0; k < 3; k++) lv_obj_clean(s_col[k]);
    for (int i = 0; i < n; i++) {
        int k = it[i].kind;
        if (k < 0 || k > 2) continue;
        total[k]++;
        if (!it[i].done) open[k]++;
        if (k == FAM_NOTE) note(s_col[k], i, &it[i]);
        else line(s_col[k], i, &it[i], k == FAM_CHORE);
    }
    for (int k = 0; k < 3; k++) {
        char b[24];
        if (k == FAM_NOTE) snprintf(b, sizeof b, "%d", total[k]);
        else snprintf(b, sizeof b, T("%d left"), open[k]);
        ui_set_text(s_cnt[k], b);
        if (!total[k]) ui_text_at(s_col[k], 8, 8, &font_m, C_DIM, T("Nothing yet. Tap +"));
    }
    for (int i = 0; i <= s_nmem; i++) {
        int who = i < s_nmem ? i : -1;
        bool on = who == s_who;
        lv_obj_set_style_bg_color(s_chips[i], ui_mix(C_CARD, who_color(who), on ? 30 : 0), 0);
        lv_obj_set_style_border_color(s_chips[i], lv_color_hex(on ? who_color(who) : C_LINE), 0);
    }
}

static void build(lv_obj_t *body) {
    s_nmem = svc_family_members(s_mem, s_memc, 4);
    if (s_who >= s_nmem) s_who = -1;
    ui_text_at(body, 26, 20, &font_s, C_MUTED, T("WRITING AS"));
    for (int i = 0; i <= s_nmem; i++) {
        int who = i < s_nmem ? i : -1;
        lv_obj_t *ch = ui_box(body, 130 + i * 142, 8, 134, 44);
        lv_obj_add_flag(ch, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(ch, 22, 0);
        lv_obj_set_style_bg_opa(ch, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(ch, 2, 0);
        avatar(ch, 6, 5, 30, who);
        ui_text_at(ch, 44, 10, &font_m, C_TEXT, who_name(who));
        lv_obj_add_event_cb(ch, who_click, LV_EVENT_CLICKED, (void *)(intptr_t)who);
        s_chips[i] = ch;
    }
    int h = ui_body_h() - 76;
    for (int k = 0; k < 3; k++) {
        lv_obj_t *c = ui_card(body, 24 + k * 300, 66, 288, h);
        ui_icon_at(c, 16, 16, &icon_22, A_FAMILY, COL_ICON[k]);
        ui_text_at(c, 48, 14, &font_m, C_TEXT, T(COL_NAME[k]));
        s_cnt[k] = ui_text_at(c, 48, 38, &font_s, C_MUTED, "");
        ui_button(c, 228, 10, 46, 46, IC_PLUS, NULL, A_FAMILY, add_click, (void *)(intptr_t)k);
        ui_button(c, 174, 10, 46, 46, IC_TRASH_2, NULL, C_MUTED, clear_click, (void *)(intptr_t)k);
        s_col[k] = ui_box(c, 16, 70, 260, h - 80);
        lv_obj_add_flag(s_col[k], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(s_col[k], LV_DIR_VER);
        lv_obj_set_scrollbar_mode(s_col[k], LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_flex_flow(s_col[k], LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(s_col[k], 8, 0);
    }
    fill();
}

static void tick(void) {   // the phone page may add items: refresh every 10 s
    static uint32_t last;
    if (lv_tick_get() - last < 10000) return;
    last = lv_tick_get();
    static fam_item_t it[MAXF];
    int n = svc_family(it, MAXF);
    if (hash_of(it, n) != s_hash && !lv_obj_get_child_count(lv_layer_top())) fill();
}

const app_t APP_FAMILY = {"family", N_("Family board"), IC_USERS, N_("Notes, chores and the shopping list, also from the phone"),
                          A_FAMILY, build, tick, false, false};
