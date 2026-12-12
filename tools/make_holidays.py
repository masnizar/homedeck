"""Generate the built-in public holiday table (firmware/components/homedeck_ui/holidays_data.c).

    python tools/make_holidays.py

The table is compiled into the firmware, so the calendar works with no network at all.
Sources (fetched when this script runs, not by the device):
  Malaysia  kalendar.ecentral.my/kalendar-YYYY  federal + state holidays, replacement days (cuti ganti),
            as gazetted; used for every year the site has (2026, 2027 when this was written).
            Later years: Google's public holiday calendar (en.malaysia), which has the main federal and
            regional holidays but not every Sultan's birthday or replacement day.
  Indonesia Google's public holiday calendar (id.indonesian): libur nasional + cuti bersama.
The device can add years the table does not have from the same Google calendars (net_fetch.c).
"""
import html
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "firmware" / "components" / "homedeck_ui" / "holidays_data.c"
UA = {"User-Agent": "Mozilla/5.0 (holiday table generator)"}

# Malaysia: index = bit in the state mask (same order as MY_STATES in core.c)
MY_STATES = ["Johor", "Kedah", "Kelantan", "Melaka", "Negeri Sembilan", "Pahang", "Perak", "Perlis",
             "Pulau Pinang", "Sabah", "Sarawak", "Selangor", "Terengganu", "WP Kuala Lumpur", "WP Labuan",
             "WP Putrajaya"]
GOOGLE_STATE = {"Malacca": "Melaka", "Penang": "Pulau Pinang", "Kuala Lumpur": "WP Kuala Lumpur",
                "Labuan": "WP Labuan", "Putrajaya": "WP Putrajaya"}
MONTHS_MS = ["Januari", "Februari", "Mac", "April", "Mei", "Jun", "Julai", "Ogos", "September", "Oktober",
             "November", "Disember"]
WEEKDAYS_MS = {"Isnin", "Selasa", "Rabu", "Khamis", "Jumaat", "Sabtu", "Ahad"}
# Google's Indonesian calendar names 1 Muharram 1448 (16 June 2026) "Hari Kedua Muharram"
FIXES = {(1, "20260616"): "Tahun Baru Islam 1448 H"}

T_TENTATIVE, T_JOINT, T_REPLACEMENT = 1, 2, 4


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=30) as r:
        return r.read().decode("utf-8", "replace") if r.status == 200 else None


def state_mask(text):
    if "Seluruh Malaysia" in text:
        return 0
    m = 0
    for i, s in enumerate(MY_STATES):
        if s in text:
            m |= 1 << i
    return m


def ecentral(year):
    """Rows of the yearly table: day, month, weekday, holiday, states."""
    try:
        s = get(f"https://kalendar.ecentral.my/kalendar-{year}")
    except Exception:
        return None
    if not s:
        return None
    t = re.sub(r"<script.*?</script>|<style.*?</style>", "", s, flags=re.S)
    lines = [x.strip() for x in html.unescape(re.sub(r"<[^>]+>", "\n", t)).split("\n") if x.strip()]
    out = []
    for i in range(len(lines) - 5):
        d, mo, wd, name, states = lines[i:i + 5]
        if states == "Negeri:":   # the 2026 page labels the column
            states = lines[i + 5]
        if d.isdigit() and mo in MONTHS_MS and wd in WEEKDAYS_MS:
            if "Seluruh Malaysia" not in states and not state_mask(states):
                print(f"  ? {year}-{mo}-{d} {name}: no state in {states!r}, skipped")
                continue
            flags = T_REPLACEMENT if name.lower().startswith("cuti ganti") else 0
            out.append((year, MONTHS_MS.index(mo) + 1, int(d), 0, flags, state_mask(states), name))
    return out or None


def google(cal, country, years_skip):
    s = get(f"https://calendar.google.com/calendar/ical/{cal}%23holiday%40group.v.calendar.google.com/public/basic.ics")
    s = s.replace("\r\n ", "").replace("\r\n", "\n")
    out = []
    for ev in s.split("BEGIN:VEVENT")[1:]:
        d = re.search(r"DTSTART;VALUE=DATE:(\d{8})", ev)
        su = re.search(r"\nSUMMARY:(.*)", ev)
        de = re.search(r"\nDESCRIPTION:(.*)", ev)
        if not d or not su:
            continue
        desc = de.group(1) if de else ""
        if desc.startswith(("Observance", "Perayaan")):
            continue
        ymd = d.group(1)
        y, m, dd = int(ymd[:4]), int(ymd[4:6]), int(ymd[6:])
        if y < 2026 or y in years_skip:
            continue
        name = su.group(1).strip().replace("\\,", ",")
        flags = 0
        for mark in ("(tentative)", "(belum pasti)"):
            if mark in name:
                flags |= T_TENTATIVE
                name = name.replace(mark, "").strip()
        if name.startswith("Joint Holiday for ") and country == 1:
            name = "Cuti Bersama " + name[len("Joint Holiday for "):]
        name = name.replace("(regional holiday)", "").strip()
        if "Cuti Bersama" in name or "Joint Holiday" in name:
            flags |= T_JOINT
        mask = 0
        if country == 0 and "Public holiday in" in desc:
            for st in desc.split("Public holiday in", 1)[1].split("\\n")[0].split("\\,"):
                st = GOOGLE_STATE.get(st.strip(), st.strip())
                if st in MY_STATES:
                    mask |= 1 << MY_STATES.index(st)
        name = FIXES.get((country, ymd), name)
        out.append((y, m, dd, country, flags, mask, name))
    return out


def cstr(s):
    s = s.encode("ascii", "ignore").decode()[:47]
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    rows, my_years = [], set()
    for y in range(2026, 2036):
        r = ecentral(y)
        if r:
            rows += r
            my_years.add(y)
    print("Malaysia from ecentral:", sorted(my_years))
    rows += google("en.malaysia", 0, my_years)
    rows += google("id.indonesian", 1, set())
    rows = sorted(set(rows))
    years = {c: sorted({r[0] for r in rows if r[3] == c}) for c in (0, 1)}
    lines = [
        "// Generated by tools/make_holidays.py: public holidays, built into the firmware (works offline).",
        "// Malaysia: kalendar.ecentral.my (" + ", ".join(map(str, sorted(my_years))) + "), Google public holiday calendar after that.",
        "// Indonesia: Google public holiday calendar (id.indonesian), libur nasional + cuti bersama.",
        '#include "core.h"',
        "",
        "const holiday_t HOLIDAYS[] = {",
    ]
    for y, m, d, c, f, mask, name in rows:
        lines.append(f"    {{{y}, {m}, {d}, {c}, {f}, 0x{mask:04X}, {cstr(name)}}},")
    lines += ["};", "const int HOLIDAY_N = sizeof(HOLIDAYS) / sizeof(HOLIDAYS[0]);",
              f"const int HOLIDAY_LAST_YEAR[2] = {{{years[0][-1]}, {years[1][-1]}}};", ""]
    OUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"{len(rows)} holidays -> {OUT}  (MY {years[0][0]}-{years[0][-1]}, ID {years[1][0]}-{years[1][-1]})")


if __name__ == "__main__":
    sys.exit(main())
