"""Monthly watch of the schools' own calendars. No AI: fetch, compare, and a plain reader per page type.

    python tools/school_watch.py                      # check every school, write data/schools.json where it can
    python tools/school_watch.py --report report.md   # also write what a person should check (GitHub issue text)
    python tools/school_watch.py --pages DIR          # read saved pages DIR/<id>.html instead of the web (tests)
    python tools/school_watch.py --init               # store the text fingerprint of each PDF source (once)

Per school, the "watch" entry in data/schools.json says where the school publishes:

  page    its calendar page. The links on it are compared with the list: a calendar for the NEXT school
          year (2027-28 while the list has 2026-27), or a source link that is no longer there, is reported.
  reader  "terms" = the page lists term starts and ends and the breaks as text. The holidays are worked
          out from it and, when they differ from the list, written to data/schools.json (the GitHub job
          turns that into a pull request for a person to check: nothing is merged automatically).
  news    a search phrase for Google News (Jakarta: Disdik publishes by decree, news sites carry the PDF);
          "must" = patterns a headline needs, all of them (so a university's 2027/2028 intake is not it).

"source_sha" (optional) is a fingerprint of the text of a PDF source: when the school replaces the
file under the same name with other dates, that is reported too.

Exit code 0 always when the run itself worked; GitHub outputs: changed=true|false, todo=<count>.
"""
import argparse
import hashlib
import html
import json
import os
import re
import sys
import urllib.parse
import urllib.request
from datetime import date, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "data" / "schools.json"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_schools import check, tidy  # noqa: E402

UA = "Mozilla/5.0 (compatible; HomeDeckSchoolWatch/1.0; +https://github.com/)"
MONTHS = {m: i + 1 for i, m in enumerate(["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"])}
MONTHS.update({"mei": 5, "agu": 8, "ags": 8, "okt": 10, "des": 12, "januari": 1, "februari": 2, "maret": 3, "juni": 6,
               "juli": 7, "agustus": 8, "oktober": 10, "desember": 12})


# ---------- fetching ----------
def fetch(url, binary=False):
    req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept-Language": "en,ms;q=0.8,id;q=0.7"})
    with urllib.request.urlopen(req, timeout=45) as r:
        data = r.read()
    return data if binary else data.decode("utf-8", errors="replace")


def page_text(src):
    """Visible text of an HTML page, one block per line."""
    s = re.sub(r"(?is)<(script|style|noscript|svg)\b.*?</\1>", " ", src)
    s = re.sub(r"(?i)<br\s*/?>|</(p|div|li|tr|h\d|td|th|a|span|section)>", "\n", s)
    t = html.unescape(re.sub(r"<[^>]+>", " ", s))
    lines = (re.sub(r"[ \t\xa0​]+", " ", l).strip() for l in t.splitlines())
    return [l for l in lines if l]


def links(src, base):
    """(absolute url, link text) of every <a> on the page."""
    out = []
    for m in re.finditer(r'(?is)<a\b[^>]*?href\s*=\s*["\']([^"\']+)["\'][^>]*>(.*?)</a>', src):
        href = html.unescape(m.group(1)).strip()
        if href.startswith(("#", "mailto:", "javascript:", "tel:")):
            continue
        text = re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", m.group(2)))).strip()
        out.append((urllib.parse.urljoin(base, href), text))
    return out


def pdf_text(data):
    import pymupdf  # pip install pymupdf
    with pymupdf.open(stream=data, filetype="pdf") as d:
        return "\n".join(p.get_text() for p in d)


def fingerprint(text):
    """Text of a calendar without spacing differences: the same dates give the same value."""
    return hashlib.sha256(re.sub(r"\s+", " ", text).strip().lower().encode()).hexdigest()[:16]


# ---------- school years ----------
def first_year(label):
    m = re.search(r"(20\d\d)", label or "")
    return int(m.group(1)) if m else None


def year_re(y):
    """2027-28, 2027-2028, 2027/28, 2027 / 2028, 2027_28, 27_28, -2728."""
    a, b = y, y + 1
    return re.compile(rf"(?<!\d)(?:{a}\s*[-/_–]\s*(?:{b}|{b % 100:02d})|{a % 100:02d}[_-]{b % 100:02d}|"
                      rf"(?<=[-_ ]){a % 100:02d}{b % 100:02d})(?!\d)")


# ---------- the "terms" reader ----------
_WD = r"(?:mon|tue|wed|thu|fri|sat|sun)[a-z]*\.?,?\s+"
_D1 = re.compile(rf"(?:{_WD})?(\d{{1,2}})(?:st|nd|rd|th)?\s+([a-z]{{3,9}})\.?(?:,?\s+(20\d\d))?", re.I)
_D2 = re.compile(r"(?<!\d)(\d{1,2})/(\d{1,2})/(20\d\d)(?!\d)")


def dates_in(line, y1):
    """Dates in a line, in order. A date without a year belongs to the school year y1/y1+1 (Aug-Dec = y1)."""
    found = []
    for m in _D2.finditer(line):
        found.append((m.start(), int(m.group(3)), int(m.group(2)), int(m.group(1))))
    for m in _D1.finditer(line):
        mon = MONTHS.get(m.group(2).lower()[:3]) or MONTHS.get(m.group(2).lower())
        if not mon:
            continue
        found.append((m.start(), int(m.group(3)) if m.group(3) else None, mon, int(m.group(1))))
    found.sort()
    out = []
    for i, (_, y, mo, d) in enumerate(found):
        if y is None:   # "Monday 05 Oct to Friday 09 Oct 2026": a later year in the line counts first
            later = [f[1] for f in found[i + 1:] if f[1]]
            y = later[0] if later and (later[0] == y1 + (mo < 8)) else y1 + (mo < 8)
        try:
            out.append(date(y, mo, d))
        except ValueError:
            pass
    return out


def label_kind(label):
    l = label.lower()
    if "public holiday" in l:
        return None
    if re.search(r"start of term|term \d+ (?:starts?|begins?)|term re-?starts|^term \d+$|^semester \d+$", l):
        return "start"
    if re.search(r"end of term|term \d+ (?:ends?|finish)", l):
        return "end"
    if re.search(r"half[- ]?term|term break|mid[- ]?term|school holidays?|\bbreak\b|holidays?$", l):
        return "break"
    if re.search(r"no school|school closed|\binset\b|professional development|staff training", l):
        return "closed"
    return None


def clean(label):
    l = re.sub(r"\(.*?\)|\*", "", label)
    l = re.sub(r"(?i)^public holiday\s*-\s*", "", l)
    return re.sub(r"\s+", " ", l).strip(" -:")


def read_terms(lines, order):
    """Holidays from a page that lists term starts/ends and breaks: [{from,to,kind,name,tentative?}]."""
    y1 = None
    for i, l in enumerate(lines):   # the school year of the table: the first "2026 - 2027" style heading
        m = re.search(r"(20\d\d)\s*[-–/]\s*(20\d\d|\d\d)(?!\d)", l)
        if m:
            y1, lines = int(m.group(1)), lines[i:]
            break
    if not y1:
        return None, None, None
    seq = []   # ("d", [dates]) or ("l", text)
    for l in lines:
        ds = dates_in(l, y1)
        if ds:
            seq.append(("d", ds))
        elif len(l) < 90:
            seq.append(("l", l))
    pairs = []   # (label, first date, last date)
    for i, (k, v) in enumerate(seq):
        if order == "date_label" and k == "d" and i + 1 < len(seq) and seq[i + 1][0] == "l":
            pairs.append((seq[i + 1][1], v[0], v[-1]))
        if order == "label_date" and k == "l":
            ds = []
            for k2, v2 in seq[i + 1:i + 3]:   # one date line, or "from" and "to" on two lines
                if k2 != "d":
                    break
                ds += v2
            if ds:
                pairs.append((v, ds[0], ds[-1]))
    starts, ends, breaks, closed = [], [], [], []
    for label, a, b in pairs:
        kind = label_kind(label)
        if kind == "start":
            starts.append(a)
            if b != a:   # "Term 1  3/8/2026  22/12/2026": the whole term
                ends.append(b)
        elif kind == "end":
            ends.append(a)
        elif kind == "break":
            breaks.append((a, b, label))
        elif kind == "closed":
            d = a
            while d <= b:
                if d.weekday() < 5:
                    closed.append((d, label))
                d += timedelta(days=1)
    if not starts or not ends:
        return None, None, None
    starts, ends = sorted(set(starts)), sorted(set(ends))
    out = []
    for e in ends:   # the gaps between terms
        nxt = [s for s in starts if s > e]
        if nxt:
            a, b, tent = e + timedelta(days=1), nxt[0] - timedelta(days=1), False
        else:   # the summer: until the day before next year's start, a guess until that calendar is out
            a, b, tent = e + timedelta(days=1), starts[0].replace(year=starts[0].year + 1) - timedelta(days=1), True
        if b < a:
            continue
        name, kind = (("Christmas holidays", "long") if a.month in (12, 1) else ("Summer holidays", "long")
                      if a.month in (6, 7, 8) else ("Easter holidays", "break") if a.month in (3, 4) else ("Term break", "break"))
        out.append({"from": a, "to": b, "kind": kind, "name": name, "tentative": tent})
    for a, b, label in breaks:   # breaks named on the page; a Monday-Friday break takes its weekends
        if a.weekday() == 0:
            a -= timedelta(days=2)
        if b.weekday() == 4:
            b += timedelta(days=2)
        half = "half" in label.lower() or "mid" in label.lower()
        nm = "Half term" if half else clean(label).capitalize()
        hit = [o for o in out if o["from"] <= b and o["to"] >= a]
        if hit:   # the page names a gap: its name wins
            o = hit[0]
            o.update({"from": min(o["from"], a), "to": max(o["to"], b), "name": nm, "kind": "half" if half else "break"})
        else:
            out.append({"from": a, "to": b, "kind": "half" if half else "break", "name": nm, "tentative": False})
    for d, label in closed:   # single days off, unless inside or next to a holiday
        near = [o for o in out if o["from"] - timedelta(days=1) <= d <= o["to"] + timedelta(days=1)]
        if near:
            near[0]["from"], near[0]["to"] = min(near[0]["from"], d), max(near[0]["to"], d)
            continue
        l = label.lower()
        nm = "Staff training day" if re.search(r"inset|professional development|staff training", l) else clean(label)
        out.append({"from": d, "to": d, "kind": "day", "name": nm, "tentative": False})
    out.sort(key=lambda o: o["from"])
    res = []
    for o in out:
        r = {"from": o["from"].isoformat(), "to": o["to"].isoformat(), "kind": o["kind"], "name": o["name"][:31]}
        if o["tentative"]:
            r["tentative"] = True
        res.append(r)
    return y1, res, starts[0]


READERS = {"terms": read_terms}


# ---------- one school ----------
def merge(school, y1, new, first_day, today):
    """Put the breaks of school year y1/y1+1 in place of the old ones of that year (and drop those long
    over). True when it changed."""
    lo, hi = date(y1, 8, 1).isoformat(), date(y1 + 1, 7, 31).isoformat()
    fixed = {b["from"]: b for b in school["breaks"] if not b.get("tentative")}
    new = [fixed[b["from"]] if b.get("tentative") and b["from"] in fixed else b for b in new]   # a known end beats a guess
    keep = [dict(b) for b in school["breaks"]
            if not (lo <= b["from"] <= hi) and b["to"] >= (today - timedelta(days=45)).isoformat()]
    for b in keep:   # last year's summer ended on a guess: now the first day back is known
        if b.get("tentative") and first_day and b["from"] < lo and timedelta(0) < first_day - date.fromisoformat(b["from"]) < timedelta(days=100):
            b["to"] = (first_day - timedelta(days=1)).isoformat()
            del b["tentative"]
    merged = sorted(keep + new, key=lambda b: b["from"])
    if merged == school["breaks"]:
        return False
    school["breaks"] = merged
    old_year = school.get("year", "")
    label = f"{y1}-{(y1 + 1) % 100:02d}" if "-" in old_year or not old_year else f"{y1}/{y1 + 1}"
    if first_year(old_year) != y1 and (first_year(old_year) or 0) < y1:
        school["note"] = school["note"].replace(old_year, label)
        school["year"] = label
    return True


def watch_school(school, pages_dir, today, init):
    """Returns (changed, [todo lines]) for one school."""
    w = school.get("watch") or {}
    sid, todo, changed = school["id"], [], False
    y = first_year(school.get("year"))
    nxt = year_re(y + 1) if y else None
    if w.get("news") and y:
        q = w["news"].format(y1=y + 1, y2=y + 2)
        try:
            rss = fetch("https://news.google.com/rss/search?" + urllib.parse.urlencode(
                {"q": q, "hl": "id", "gl": "ID", "ceid": "ID:id"}))
            hits = []
            for item in re.findall(r"(?s)<item>(.*?)</item>", rss):
                t = html.unescape(re.sub(r"<.*?>", "", (re.search(r"(?s)<title>(.*?)</title>", item) or [None, ""])[1]))
                link = (re.search(r"(?s)<link>(.*?)</link>", item) or [None, ""])[1].strip()
                if nxt.search(t) and all(re.search(m, t, re.I) for m in w.get("must", [])):
                    hits.append((t, link))
            if hits:
                todo.append(f"**{school['name']}**: the {y + 1}/{y + 2} calendar seems to be out:")
                todo += [f"  - [{t}]({u})" for t, u in hits[:5]]
        except Exception as e:  # noqa: BLE001 (a site down is a line in the report, not a failed run)
            todo.append(f"**{school['name']}**: news search failed ({e.__class__.__name__}: {e})")
    if not w.get("page"):
        return changed, todo
    try:
        if pages_dir:
            src = (Path(pages_dir) / f"{sid}.html").read_text(encoding="utf-8", errors="replace")
        else:
            src = fetch(w["page"])
    except Exception as e:  # noqa: BLE001
        return changed, todo + [f"**{school['name']}**: page could not be read ({e.__class__.__name__}: {e}) {w['page']}"]
    ls = links(src, w["page"])
    if nxt:   # a calendar for the next school year
        found = sorted({u for u, t in ls if nxt.search(t) or nxt.search(urllib.parse.unquote(u))})
        if found and not w.get("reader"):
            todo.append(f"**{school['name']}**: a {y + 1}-{(y + 2) % 100:02d} calendar is out, add its dates:")
            todo += [f"  - {u}" for u in found[:4]]
        elif found:
            todo.append(f"**{school['name']}**: a {y + 1}-{(y + 2) % 100:02d} calendar is out (the page reader takes "
                        f"it once the page shows it; until then add it by hand if needed): " + ", ".join(found[:3]))
    srcurl = school.get("source", "")
    if srcurl.lower().endswith(".pdf"):
        on_page = {urllib.parse.unquote(u).split("?")[0] for u, _ in ls}
        if urllib.parse.unquote(srcurl).split("?")[0] not in on_page:
            cur = sorted({u for u, t in ls if y and year_re(y).search(t + " " + urllib.parse.unquote(u))})
            todo.append(f"**{school['name']}**: the calendar in the list is no longer linked on its page; check for "
                        f"changed dates" + (": " + ", ".join(cur[:3]) if cur else f" ({w['page']})"))
        elif not pages_dir:
            try:
                txt = pdf_text(fetch(srcurl, binary=True))
                fp = fingerprint(txt) if len(txt.strip()) > 200 else None   # a scanned page has no text to compare
                if not fp:
                    pass
                elif init and not school.get("source_sha"):
                    school["source_sha"] = fp
                    changed = True
                elif school.get("source_sha") and fp != school["source_sha"]:
                    todo.append(f"**{school['name']}**: its calendar file was changed, check the dates: {srcurl} "
                                f"(then set source_sha to {fp})")
            except Exception as e:  # noqa: BLE001
                todo.append(f"**{school['name']}**: calendar file could not be read ({e.__class__.__name__}) {srcurl}")
    reader = READERS.get(w.get("reader"))
    if reader:
        y1, new, first_day = reader(page_text(src), w.get("order", "date_label"))
        if not new:
            todo.append(f"**{school['name']}**: the page reader found no term dates (page changed?): {w['page']}")
        elif merge(school, y1, new, first_day, today):
            changed = True
            todo.append(f"**{school['name']}**: dates updated from its page ({y1}-{(y1 + 1) % 100:02d}); "
                        f"check them in the pull request")
    return changed, todo


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--report")
    ap.add_argument("--pages")
    ap.add_argument("--init", action="store_true")
    ap.add_argument("--only")
    a = ap.parse_args()
    doc = json.loads(SRC.read_text(encoding="utf-8"))
    today = date.today()
    changed, todo = False, []
    for s in doc["schools"]:
        if a.only and s["id"] != a.only:
            continue
        c, t = watch_school(s, a.pages, today, a.init)
        changed |= c
        todo += t
        print(f"{s['id']:12} {'changed' if c else 'same':8} {len(t)} to check", flush=True)
    if changed:
        errs = check(doc)
        if errs:   # never publish a broken list: report instead
            todo.append("**The new list did not pass the checks**, nothing written:\n" + "\n".join("  - " + e for e in errs))
            changed = False
        else:
            doc["updated"] = today.isoformat()
            SRC.write_text(tidy(doc), encoding="utf-8")
    report = ("# School calendars to check\n\n" + "\n".join(f"- {t}" if not t.startswith("  ") else t for t in todo) +
              f"\n\n_Checked {today.isoformat()} by tools/school_watch.py._\n") if todo else ""
    if a.report:
        Path(a.report).write_text(report, encoding="utf-8")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
            f.write(f"changed={'true' if changed else 'false'}\ntodo={sum(1 for t in todo if not t.startswith('  '))}\n")
    print(report or "nothing to check")


if __name__ == "__main__":
    main()
