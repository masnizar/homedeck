"""Checks for tools/school_watch.py, run before every watch (and by hand: python tools/test_school_watch.py).

The pages in tools/tests/ are the term-date tables of two schools as they were on 2026-12-12: the reader
must give exactly the holidays in the list for them, or the monthly job stops before it writes anything.
"""
import sys
from datetime import date
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import school_watch as w  # noqa: E402

FAILS = []


def expect(what, got, want):
    if got != want:
        FAILS.append(f"{what}:\n    got  {got}\n    want {want}")


def page(name):
    return (HERE / "tests" / name).read_text(encoding="utf-8").splitlines()


B = lambda a, b, k, n, t=False: dict({"from": a, "to": b, "kind": k, "name": n}, **({"tentative": True} if t else {}))  # noqa: E731

# Alice Smith: dates first, then what they are ("date_label")
y1, got, first = w.read_terms(page("alice-smith.txt"), "date_label")
expect("alice year", (y1, first), (2026, date(2026, 8, 20)))
expect("alice breaks", got, [
    B("2026-09-01", "2026-09-01", "day", "Staff training day"),
    B("2026-10-10", "2026-10-18", "half", "Half term"),
    B("2026-12-12", "2027-01-04", "long", "Christmas holidays"),
    B("2027-02-05", "2027-02-05", "day", "Chinese New Year Eve"),
    B("2027-02-09", "2027-02-09", "day", "Staff training day"),
    B("2027-03-10", "2027-03-30", "break", "Term break"),
    B("2027-07-03", "2027-08-19", "long", "Summer holidays", True),
])

# BSKL: what first, then the dates ("label_date"); "Monday 05 Oct to Friday 09 Oct 2026" has one year
y1, got, first = w.read_terms(page("bskl.txt"), "label_date")
expect("bskl year", (y1, first), (2026, date(2026, 8, 13)))
expect("bskl breaks", got, [
    B("2026-10-03", "2026-10-11", "half", "Half term"),
    B("2026-12-11", "2027-01-03", "long", "Christmas holidays"),
    B("2027-02-06", "2027-02-14", "half", "Half term"),
    B("2027-04-03", "2027-04-18", "break", "Easter holidays"),
    B("2027-06-26", "2027-08-12", "long", "Summer holidays", True),
])

# Spectrum-style table: label, then "from" and "to" on two lines, d/m/yyyy
y1, got, first = w.read_terms(["2026/2027", "Term 1", "3/8/2026", "22/12/2026", "School Holidays Mid Term 1", "08/10/2026",
                               "16/10/2026", "Term 2", "04/1/2027", "12/03/2027"], "label_date")
expect("d/m table", got[:2], [B("2026-10-08", "2026-10-18", "half", "Half term"), B("2026-12-23", "2027-01-03", "long", "Christmas holidays")])

# next school year in link texts and file names, and not in other numbers
r = w.year_re(2027)
for s in ["2027-28", "Calendar 2027-2028 FINAL", "2027/2028", "2027 – 2028", "SB-elc-Calendar-2027-28-v-May26.pdf",
          "term_dates_academic_years_27_28.pdf", "Term-Dates-2728_page"]:
    expect(f"year_re finds {s!r}", bool(r.search(s)), True)
for s in ["2026-27", "2027-2029", "x202728y", "12027-28", "rev=a2728b"]:
    expect(f"year_re skips {s!r}", bool(r.search(s)), False)

# merge: a known summer end is kept over the page's guess; old breaks drop off; the year moves on
school = {"id": "t", "year": "2026-27", "note": "British  ·  term dates 2026-27", "breaks": [
    B("2026-01-01", "2026-01-02", "day", "Long ago"),
    B("2027-07-03", "2027-08-22", "long", "Summer holidays"),
]}
new = [B("2026-10-10", "2026-10-18", "half", "Half term"), B("2027-07-03", "2027-08-19", "long", "Summer holidays", True)]
expect("merge changed", w.merge(school, 2026, new, date(2026, 8, 20), date(2026, 12, 12)), True)
expect("merge result", school["breaks"], [B("2026-10-10", "2026-10-18", "half", "Half term"),
                                         B("2027-07-03", "2027-08-22", "long", "Summer holidays")])
expect("merge again = same", w.merge(school, 2026, new, date(2026, 8, 20), date(2026, 12, 12)), False)
school = {"id": "t", "year": "2026-27", "note": "term dates 2026-27",
          "breaks": [B("2027-07-03", "2027-08-19", "long", "Summer holidays", True)]}
w.merge(school, 2027, [B("2027-10-09", "2027-10-17", "half", "Half term")], date(2027, 8, 23), date(2027, 6, 1))
expect("next year: guessed summer end fixed", school["breaks"][0], B("2027-07-03", "2027-08-22", "long", "Summer holidays"))
expect("next year: label", (school["year"], school["note"]), ("2027-28", "term dates 2027-28"))

if FAILS:
    sys.exit("FAIL\n  " + "\n  ".join(FAILS))
print("PASS: school_watch reader, year links, merge")
