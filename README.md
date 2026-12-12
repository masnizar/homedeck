# HomeDeck: home display for the Guition JC1060F570C

Firmware and simulator for the 7" ESP32-S31 touch display (JC1060F570C-I-W-Y, 1024 x 600 RGB565,
GT911 touch, ES8389 audio with two NS4150 speaker amps, microSD, 100 Mbit Ethernet).

One set of screens (`firmware/components/homedeck_ui`, C + LVGL 9.6) is compiled three ways:

| Target | What it is | Command |
|---|---|---|
| PC simulator | Window 1024 x 600, mouse = finger | `python sim/build.py --run` |
| Screenshots | Every app to `sim/out/*.png` + `_sheet.png` | `python sim/build.py --shots` |
| Browser simulator | Same code as WebAssembly in one HTML page | `python sim/build.py --web` → `sim/web/index.html` |
| Device | ESP-IDF 6.1 firmware | see "Flashing" below |

Simulator options: `--time 2026-12-12T19:55 --speed 60 --app prayer` (start time in local time, time-lapse,
first app). Needs `pip install ziglang pillow`; SDL2 is in `sim/third_party`. The first build compiles all of
LVGL (about 9 minutes); later builds only recompile changed files.

## Screenshots

From the simulator (`python sim/build.py --shots`), the same code that runs on the display.

| | |
|---|---|
| ![Today](docs/screens/home.png) | ![Clock](docs/screens/clock.png) |
| **Today**: time, Hijri date, next prayer, weather, holidays | **Clock**: world clocks and alarms |
| ![Prayer times](docs/screens/prayer.png) | ![Calendar](docs/screens/calendar.png) |
| **Prayer times** with a qibla compass set to the room | **Calendar**: public and school holidays |
| ![Prayer times in Ramadan](docs/screens/prayer-ramadan.png) | |
| **In Ramadan**: Imsak with its countdown | |
| ![Weather](docs/screens/weather.png) | ![Air quality](docs/screens/air.png) |
| **Weather**: now, 24 hours, 7 days | **Air quality** with haze alert |
| ![Photo frame](docs/screens/photos.png) | ![Family board](docs/screens/family.png) |
| **Photo frame** | **Family board**: notes, chores, shopping |
| ![Network watch](docs/screens/netwatch.png) | ![Internet speed test](docs/screens/netwatch-speed.png) |
| **Network watch**: servers and the internet | **Internet speed test** |
| ![Night clock, Bold face](docs/screens/night-bold-blue.png) | ![Night clock, Analog face](docs/screens/night-analog.png) |
| **Night clock**: Bold face in blue | **Night clock**: Analog face (6 faces, 5 colours) |
| ![Settings](docs/screens/settings-display.png) | |
| **Settings**: display and language | |
| ![Today in Bahasa Indonesia](docs/screens/home-id.png) | ![Speed test in Bahasa Indonesia](docs/screens/netwatch-speed-id.png) |
| The screen in **Bahasa Indonesia** | |

## Runs on its own

HomeDeck is its own small operating system for the board: nothing needs a phone or an app.

- **First start**: a wizard on the screen asks for the country (Malaysia or Indonesia), the city (19 Malaysian,
  39 Indonesian; sets the state for holidays, the time zone and the prayer method), Wi-Fi (optional, scan +
  on-screen keyboard) and checks the time. Settings > About > Run again repeats it.
- **Without internet** the clock, prayer times, azan, Hijri calendar, public holidays, Quran from the SD card,
  photos from the SD card, family board, timer and night clock all work. Internet adds the exact time (NTP),
  weather, air quality, Quran streaming, Google Photos, tennis and the holidays of later years.
- **Phone, optional**: the display serves a page at `http://<display ip>/` (or `http://192.168.4.1/` on its own
  hotspot `HomeDeck-XXXX`, with a Wi-Fi QR code on the screen): family board, photo upload to the SD card, and
  the settings that are long to type (Wi-Fi password, Home Assistant token, network watch, family names).
  It can be switched off in Settings > Wi-Fi + phone. The hotspot also comes on by itself when no Wi-Fi is set
  up or the home network fails, and goes away once the home network connects.
- **Language**: English, or Bahasa Indonesia in Settings > Display + language (day, month and prayer names
  too: Dzuhur, Ashar, Isya). Offline voice commands stay English; with Google Speech you can speak Indonesian.
  Translations live in `tools/lang/id/*.tsv`; `python tools/make_lang.py` builds `lang_id.c` and lists any
  screen text that has no translation yet (it then shows in English).
- **Time without internet**: Settings > Display + language sets it by hand. The board has no clock battery, so after
  a power cut it needs the internet or a new setting.

## Apps (v0.4.0)

| App | Data on the device | Simulator |
|---|---|---|
| Today (dashboard) | clock, Gregorian + Hijri date, next prayer ring, weather with AQI, next public holidays, prayer strip | sample weather |
| Clock | big clock, world clocks without daylight saving (Jakarta, Makkah, Dubai, New Delhi); **alarms**: up to 6, a fixed time or minutes before/after a prayer ("20 min before Subuh"), once or on chosen days, chime or azan, Snooze 9 min / Stop on any screen, next alarm on the night clock | real |
| Calendar | public holidays of the chosen country and state: month grid, Hijri days, weekend by state (Fri-Sat in Kedah, Kelantan, Terengganu), cuti bersama, replacement days, coming up list | real holidays |
| Prayer times | JAKIM, Kemenag, MUIS or MWL; Shafi'i or Hanafi Asr; safety minutes; bell per prayer; Imsak (Subuh - 10 min) with countdown, shown in Ramadan only; qibla compass that points the real way in the room once Settings > Prayer times > Screen direction is set (the board has no compass sensor: read the heading on a phone while facing the screen); next 4 days | real |
| Azan player | WAV files in `/sdcard/azan` (16-bit PCM), volume, softer Subuh, reminder chime before, which prayers | sample files |
| Quran | 114 surahs, 6 reciters streamed from cdn.mp3quran.net (or `/sdcard/quran/001.mp3`..`114.mp3` offline), next surah, sleep timer, volume; the azan pauses it | list real, no sound |
| Weather | Open-Meteo, no key: now, 24 h, 7 days | sample |
| Air quality | Open-Meteo air-quality API, no key: US AQI with the Malaysian API / Indonesian ISPU word, PM2.5, PM10, ozone, NO2, next 24 h, 4-day highs; haze pill in the top bar + chime when it crosses the alert level | sample hazy day |
| Photo frame | full-screen slideshow with cross-fade and clock; JPEGs from `/sdcard/photos` (also sent from a phone) + photos picked in Google Photos (Picker API, QR sign-in); can be the idle screen | painted samples |
| Family board | notes, chores with who does them, shopping list; on-screen keyboard; names in Settings; phone page | sample items |
| Home control | Home Assistant REST (address + token in Settings): lights, switches, AC (+/-), fan, blinds, lock, scenes; entities found by themselves | sample |
| Zigbee hub | screen ready; **Zigbee/Thread stack not in the build yet** (needs esp-zigbee-sdk / OpenThread for esp32s31) | sample devices |
| Voice | wake word ("Hi ESP", or Hey Buddy / Hey Nova / Sophia / tap only) and 84 English commands offline with ESP-SR; optional Google Speech-to-Text for everything else (also Malay / Indonesian); see Voice below | scripted phrases |
| Tennis today | ATP + WTA matches of the day from ESPN's public scoreboard JSON (live, upcoming, results), every minute while open and live | fictional matches |
| Timer | presets 1-45 min, chime | real |
| Markets | **no source wired on the device yet** | sample |
| Network watch | Every 30 s, up to 6 hosts: TCP connect (`Name=host:port`, `Name=https://host` such as ESXi) or a page that must answer (`Name=http://host:8000/sap/public/ping` for SAP); last 30 results, up/down since, HTTP error shown. **Speed test** page: ping + jitter, download, upload against Cloudflare's speed test servers (about 20 s, as fast as the display's own Wi-Fi allows), last 6 results kept | ESXi, SAP + sample hosts; a made-up speed test |
| Night clock | stand-by clock after Isyak + 1 h: 6 faces (big digits, analog, stacked hours/minutes with date and weather, prayer ring, words, bold: heavy rounded digits that overlap); swipe up/down = face, left/right = colour (red, amber, white, teal, blue); slow drift against burn-in | real |
| Status | Wi-Fi, IP, uptime, RAM, PSRAM, chip temperature | sample |
| Settings | Wi-Fi + phone, location + holidays, prayer method, display + time, smart home, family + alerts, about | real |

### Public holidays

Built into the firmware (`tools/make_holidays.py` → `holidays_data.c`, 255 days):

- **Malaysia 2026-2027** from kalendar.ecentral.my (federal + every state holiday, Sultans' birthdays,
  cuti ganti); **2028-2031** from Google's public holiday calendar (en.malaysia, with the states it names).
- **Indonesia 2026-2027** from Google's Indonesian calendar (id.indonesian): national holidays and cuti
  bersama; "Perayaan" (observances) are left out. Tentative dates are marked.

For years after the built-in table, the device downloads the same Google calendar once a week (parser
tested on the PC with the live files: 86 Malaysian days 2028-2031, Indonesian 2026-2027). Without internet,
later years are estimated (fixed dates + Islamic holidays from the tabular Hijri calendar, marked "estimated").
Islamic dates are announced after the moon sighting, so the built-in dates can move by a day; re-run
`make_holidays.py` before a release.

### School holidays

Settings > Family + alerts > School holidays: up to 3 schools at once (children at different schools), each
with its own colour; Off; or "Own school dates" typed on the phone
page (one line per break: `2027-03-20 2027-04-04 Easter holidays`, or one date for a closure day). Shown as
a band in Calendar, on the Today card ("until 4 Jan · 23 days left") and by voice ("bila cuti sekolah").

The school list is one file, `data/schools.json` (school year 2026-27, from each source's own calendar):

| School | Source |
|---|---|
| Sekolah negeri DKI Jakarta | Keputusan Kadisdik DKI No. 346 Tahun 2026 (via detik.com and presenq.com; official PDF not read): libur semester 19 Dec - 2 Jan, 26 Jun - 10 Jul |
| The Alice Smith School, Kuala Lumpur | alice-smith.edu.my/join/term-dates (2026-27) + Academic Calendar 2027-2028 (PDF) |
| British International School KL, Petaling Jaya | nordangliaeducation.com term dates page |
| Epsom College in Malaysia, Negeri Sembilan | ECM Term Dates 2026-27 (PDF) |
| Imperial International School, Perak | 2026-2027 IIS School Calendar (PDF) |
| elc International School, Sungai Buloh | Academic Calendar 2026-2027 SB campus (PDF, version Nov 2026) + 2027-2028 (PDF, version May 2026) |
| IMAS International School, Putrajaya | imas.edu.my academic calendar 2026-2027, primary + secondary (PDF) |
| Spectrum International School, Putrajaya / KL | spectrumiis.edu.my Academic Year Calendar 2026/2027 (PDF) |

Breaks are stored with the weekends around them; a summer that ends on an estimated date (until the
school publishes its next year) is marked tentative. When a school has nothing after today, Today and
Calendar say "next calendar not out yet". Not found or not readable: Garden International School, ISKL,
Mont'Kiara International School, KTJ (2026-27 PDF gone), Tenby, Sunway, Sekolah Indonesia Kuala Lumpur
(no calendar online; only the first day, 13 Jul 2026, was reported): use "Own school dates" for these.

#### How the school list stays up to date (no AI)

1. **The display** downloads `schools.json` once a week from GitHub (menuconfig: HomeDeck > School holiday
   list, the raw address of `data/schools.json`), keeps a copy on the SD card and uses it when it is valid
   and not older than the copy built into the firmware. Settings > About shows which list is in use.
   Chosen schools are kept by id, so a longer list never mixes them up.
2. **A monthly GitHub job** (`.github/workflows/school-watch.yml`, the 1st of each month) runs
   `tools/school_watch.py`. Per school, the `watch` entry in the JSON says where it publishes:
   - every school page: is a calendar for the **next** school year linked (2027-28, 2027/2028, 27_28 ...)?
     Is the calendar in the list still linked? Did a PDF's text change (`source_sha`)?
   - schools whose page lists term dates as text (`"reader": "terms"`: Alice Smith, BSKL) are read
     completely: breaks = the gaps between terms + named breaks + days with no school.
   - Jakarta: Google News is searched for "kalender pendidikan 2027/2028 jakarta".
3. New dates go into a **pull request**; anything a person has to do (a PDF calendar to type in) goes into
   one issue, "School calendars to check". Nothing is merged automatically: check the dates against the
   school's calendar, merge, and every display has them within a week.

PDF calendars drawn as coloured grids (BSKL, IMAS, elc, Alice Smith 2027-28) cannot be read reliably as
text, so for those the job says when a new one is out and links it. Add the breaks to `data/schools.json`,
set `year` (e.g. `2027-28`), then `python tools/make_schools.py` (checks the file and refreshes the copy
built into the firmware) and `python tools/test_school_watch.py`.

Repository settings for the job: Settings > Actions > General > Workflow permissions "Read and write" and
"Allow GitHub Actions to create and approve pull requests". The repository must be public for the display
to download the file without a token.

### Voice

1. **Wake word** (Voice > Options): "Hi ESP" (default), "Hey Buddy", "Hey Nova", "Sophia" (ESP-SR WakeNet10,
   English, offline), or "Tap only" (the microphone button). "Hey HomeDeck" would need a wake word trained by
   Espressif (paid), so it is not offered.
2. **Speech to text** (Voice > Options):
   - *Offline commands* (default): ESP-SR MultiNet7 English recognises the 84 fixed phrases in
     `homedeck_ui/voice_cmds.c` (Voice > What can I say). Nothing leaves the house. Free speech, Malay and
     Indonesian are not possible offline (ESP-SR has English and Chinese only).
   - *Offline + Google*: the list first; when it does not match, the recorded phrase (up to 8 s) goes to
     Google Cloud Speech-to-Text (v1, `command_and_search`, en-US + ms-MY + id-ID).
   - *Google only*: every phrase goes to Google.
   Google needs an API key (Voice > Options > Enter key, or the phone page Settings): Google Cloud console,
   enable "Cloud Speech-to-Text API", Credentials > Create API key, restrict the key to that API. Billing must be
   on; about 60 minutes a month are free, then it is paid per use.
3. **The answer**: the phrase goes through `voice_answer()` (the same code for both ways) and is shown in
   Voice; there is no spoken answer (ESP-SR's offline TTS is Chinese only).

Commands include: "set alarm for six thirty" (4:30 to 9:00 in quarter hours), "wake me up thirty minutes before
subuh", "when is my alarm", "stop the alarm", "snooze", "set timer for ten minutes", "turn off the living room
light", "next prayer", "weather today", "play surah yasin", "add milk to the shopping list", "good morning",
"good night". With Google, free forms work too: "kejutkan saya jam 5.30 pagi", "alarm satu jam sebelum subuh".
The simulator test `sim/build/homedeck_sim.exe --voice-test` runs every command (and some free phrases)
through `voice_answer()` and checks the alarm logic.

Air quality uses the US EPA AQI scale (what Open-Meteo gives). Malaysia's API and Indonesia's ISPU use
similar bands but are calculated differently, so the local word is a guide, not the official reading.

### Google Photos (Photo frame)

Since 2025 Google's Library API only returns photos an app uploaded itself, so a frame cannot browse an album.
The firmware uses the **Picker API**: on "Link", the screen shows a QR + code for google.com/device (OAuth for
TVs and limited-input devices); then a second QR opens Google Photos on the phone, you pick the photos
(up to 2000), and the display saves copies sized 1024 x 600 to `/sdcard/photos/google`. Pick again to change
them. You need your own Google Cloud OAuth client (type "TVs and Limited Input devices", Photos Picker API
enabled, your Google account as test user) in menuconfig. Not tested yet: whether Google accepts the
Picker scope in the device flow (its Picker docs mention limited-input devices, but this exact flow has not
run here). SD card photos work without any of this.

### Tennis data

tennistv.com/live-schedule is a JavaScript app with no public feed. ESPN's
`site.api.espn.com/apis/site/v2/sports/tennis/{atp,wta}/scoreboard` answers plain JSON without a key
(checked 2026-12-12: Next Gen ATP Finals, 4 matches today; WTA empty, off-season). It is an unofficial
endpoint and can change without notice. The parser was tested on the PC with that day's live JSON.

## Flashing (when the board arrives)

Untested on hardware: the board has not arrived and no ESP-IDF with the `esp32s31` target is installed on
this laptop, so the firmware has **not been compiled yet**. Pins come from Guition's own board files
(`guition/guition_boards` 0.3.0, board `jc1060f570c`), whose README says configurations are not all tested.

1. Install ESP-IDF 6.1 with the EIM installer (it must list `esp32s31`).
2. In `firmware/`:
   ```
   idf.py set-target esp32s31
   idf.py bmgr -b jc1060f570c
   idf.py menuconfig        # HomeDeck: first-start defaults (optional) + Google client for Photos
   idf.py build flash monitor
   ```
3. Back up the factory firmware first (`esptool.py read_flash 0 0x1000000 factory.bin`).

Expect the first build to need fixes: ESP-IDF 6.1, esp_board_manager 0.7.3 and esp_lvgl_adapter 0.7.1 are
new, and these files follow Guition's example (`guition_boards_test`) rather than a build run here.

## Layout

```
firmware/
  components/homedeck_ui/   all screens, setup wizard + core.c (time, Hijri, prayer, qibla), region.c
                           (countries, cities, prayer methods, holidays), holidays_data.c, fonts
  main/                    app_main, display (board manager + LVGL adapter), svc_device (NVS settings),
                           net_fetch (Wi-Fi + hotspot, NTP, Open-Meteo weather + air, holidays,
                           Home Assistant, network watch, ESPN tennis), schools_dl (schools.json),
                           sound (ES8389 tones, azan WAV, PCM for the Quran), photo (SD + Google Photos
                           Picker, esp_jpeg), family (NVS + phone page: board, photos, settings), quran (esp_audio_codec MP3),
                           speedtest (Cloudflare ping / download / upload)
sim/                       lv_conf.h, svc_sim.c (sample data), sim_main.c (SDL), web_main.c (wasm), build.py
tools/make_fonts.py        Barlow + Nunito Black digits (OFL) + Lucide icons (ISC) -> LVGL fonts
tools/make_holidays.py     ecentral + Google holiday calendars -> holidays_data.c
docs/screens/              screenshots for this page
tools/make_lang.py         tools/lang/id/*.tsv (Bahasa Indonesia) -> lang_id.c, missing-text report
tools/make_schools.py      data/schools.json (school holidays) -> checked + school_data.c
tools/school_watch.py      monthly check of the schools' pages (GitHub job), test_school_watch.py + tests/
data/schools.json          the school list the displays download
third_party/lvgl-9.6.0     LVGL for the simulator (the device gets it from the component registry);
                           not in git: unpack the LVGL v9.6.0 release here, and SDL2 2.30.9 (mingw) into
                           sim/third_party/SDL2-2.30.9
```

## Known limits of v0.4.0

- Voice (firmware/main/voice.c) is written from the ESP-SR 2.6 headers and Guition's board files but never
  run: ESP-SR support for the ESP32-S31 is "preliminary"; the microphones share the I2S bus with the
  speaker (read at 48 kHz and reduced to 16 kHz; listening pauses while a 44.1 kHz MP3 plays); the AFE
  channel order "MMRN" (MIC1, MIC2, reference, unused) and the Kconfig names of the wake word models in
  `sdkconfig.defaults` must be checked in menuconfig. The partition table now has a 5.5 MB "model"
  partition for the speech models and two 5 MB app slots (was 6 MB + 3.8 MB storage).

- Firmware not compiled yet (see Flashing); the new Wi-Fi scan / hotspot / phone settings code is untested.
- Holidays: Indonesia only to 2027 built in (Google has no later years yet); Islamic dates can move by a
  day after the moon sighting; Google's English names are used for Malaysian years after 2027.
- Home Assistant: polled every 15 s; without a menuconfig list the first 16 entities by type are shown.
- Photo frame: baseline JPEG only (no progressive, no HEIC), EXIF rotation ignored; the file name is the caption.
- Quran: streaming needs a steady connection (one reconnect with a Range request); length is estimated
  from bytes per second until the end. No ayah text on screen (needs an Arabic font with shaping).
- Phone page has no login: anyone on the home Wi-Fi (or the hotspot) can use it; it can be switched off.
- Wi-Fi password and the HA token are stored in NVS unencrypted (no flash encryption set up).
- Ethernet is not started yet (PHY pins not in the board files).
- The speed test (firmware/main/speedtest.c) has not run on the board yet: the numbers are limited by the
  display's Wi-Fi and TLS on the ESP32, so expect less than a phone on the same network.
