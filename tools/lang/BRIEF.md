# Brief: Bahasa Indonesia for the HomeDeck screen

Project: D:\claude\ESP32-Display7 — LVGL 9.6 UI for a 7" 1024x600 home display (C, firmware/components/homedeck_ui),
also built as a PC simulator. English is the base language. A Settings choice (LANG_EN / LANG_ID) switches the
screen to Bahasa Indonesia. Infrastructure is DONE, read it first:
- core.h: `const char *T(const char *en)` returns the Indonesian line or the English text unchanged;
  `#define N_(s) (s)` marks English texts inside static tables; i18n_lang() gives the current language.
- i18n.c: MONTH, MONTH3, WDAY, WDAY3, HMONTH, PRAYER arrays already switch language by themselves. Do not touch.
- shell.c: ui_label / ui_text_at / ui_button / ui_pill / ui_set_text already call T() on the text they get.
  So a plain literal passed straight to them is translated at run time, BUT tools/make_lang.py only finds texts
  written as T("...") or N_("..."). Therefore wrap them anyway.
- tools/make_lang.py: collects T("...")/N_("...") literals from homedeck_ui/*.c, reads tools/lang/id/*.tsv,
  writes lang_id.c, and lists missing texts and problems (format codes must match).
- tools/lang/GLOSSARY.md: the words to use. Follow it.

Your job, only in YOUR files (listed in your prompt; other agents edit the other files at the same time, so never
edit a file that is not yours, and never edit core.h, ui.h, svc.h, shell.c unless it is in your list):
1. Wrap every English text the user can SEE in T("..."), including printf format strings:
   snprintf(b, n, T("in %d min"), m). For static tables of texts use N_("...") in the table and T(tbl[i])
   where it is shown (or pass it to ui_label & co, which call T()). app_t entries: wrap name and blurb in N_().
   Conditional texts: `x ? T("on") : T("off")`. Texts built from pieces: prefer one whole format string per
   sentence so Indonesian word order can differ (e.g. "%d days left" -> "%d hari lagi").
   Never wrap: ids, settings keys, JSON keys, URLs, file paths, icon glyphs (IC_*), log messages, numbers/units only
   ("%d ms", "%02d:%02d", "%.0f\xC2\xB0"), proper names (city, school, surah names), and the two language chips
   "English" and "Bahasa Indonesia" in app_settings.c.
   One literal per T(): no "abc" "def" concatenation inside T() — join them into one literal.
   Same English text with two different meanings: make the English texts differ slightly, rarely needed.
2. Write tools/lang/id/<yourgroup>.tsv: one line per text, `English<TAB>Indonesian`, English EXACTLY as in the C
   literal (same \xC2\xB7 escapes, same \" escapes, same %d codes in the same order). Use real UTF-8 nowhere;
   if the English has \xC2\xB7 keep it as the same escape in the Indonesian. Lines starting with # are comments.
   Keep Indonesian about as short as the English — labels have fixed widths; abbreviate where needed (mnt, j, dtk).
   Natural, everyday Indonesian as on a phone in Indonesia (not Malay: "Pengaturan" not "Tetapan", "besok" not
   "esok", "jam" not "pukul" for short labels). Texts that are the same in both languages need no line.
3. Check: `python tools/make_lang.py` must show no "problem" lines and no "missing" lines for your files.
   Compile-check each file you changed (do NOT run sim/build.py — others build at the same time):
   python -m ziglang cc -fsyntax-only -std=gnu11 -w -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DHOMEDECK_SDL -Isim -Ithird_party/lvgl-9.6.0 -Ifirmware/components/homedeck_ui -Isim/third_party/SDL2-2.30.9/x86_64-w64-mingw32/include firmware/components/homedeck_ui/<file>.c
   (run from D:\claude\ESP32-Display7).
4. Do not change behaviour or layout. Do not edit with bulk find/replace scripts that could hit the wrong
   occurrence; use the Edit tool. Report: files changed, number of texts, anything you were unsure about
   (texts that may be too long in Indonesian, places you did not wrap and why).
