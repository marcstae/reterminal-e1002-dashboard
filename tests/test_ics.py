#!/usr/bin/env python3
"""Checks the firmware's iCal parser (src/core/ics.cpp) against the Python reference
implementation `recurring_ical_events`.

The C++ parser is compiled for the Mac (tools/build_host.sh) and asked for the events of
many 14-day windows, exactly like the device asks for "today + 13 days". Every window is
compared occurrence by occurrence: start, end, all-day flag and title.

    python3 tests/test_ics.py                  # synthetic test calendar (tests/data)
    python3 tests/test_ics.py --ics my.ics     # any other calendar, e.g. your own
"""
import argparse, os, subprocess, sys
from collections import Counter
from datetime import date, datetime, timedelta
from zoneinfo import ZoneInfo

import icalendar, recurring_ical_events  # pip install -r tools/requirements.txt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TZ = ZoneInfo("Europe/Zurich")
DAYS = 14


def norm(title):
    """Title as the panel can show it (the firmware maps typographic characters to ASCII
    and drops emoji, the fonts are Latin-1), so only the scheduling is compared."""
    for a, b in (("\u2013", "-"), ("\u2014", "-"), ("\u2018", "'"), ("\u2019", "'"),
                 ("\u201c", '"'), ("\u201d", '"'), ("\u201e", '"'), ("\u2026", "...")):
        title = title.replace(a, b)
    return " ".join("".join(c for c in title if ord(c) < 256).split())


def reference(cal, start, end):
    out = set()
    for ev in recurring_ical_events.of(cal).between(start, end):
        if str(ev.get("STATUS", "")).upper() == "CANCELLED":
            continue
        s, e = ev["DTSTART"].dt, ev["DTEND"].dt if "DTEND" in ev else None
        all_day = not isinstance(s, datetime)
        if all_day:
            e = e or s + timedelta(days=1)
            s, e = (datetime(d.year, d.month, d.day, tzinfo=TZ) for d in (s, e))
        else:
            if s.tzinfo is None:
                s = s.replace(tzinfo=TZ)
            e = e if e is not None else s
            if e.tzinfo is None:
                e = e.replace(tzinfo=TZ)
        out.add((int(s.timestamp()), int(e.timestamp()), int(all_day), norm(str(ev.get("SUMMARY", "")))))
    return out


def firmware(tool, path, start, end):
    res = subprocess.run([tool, "ics", path, str(int(start.timestamp())), str(int(end.timestamp()))],
                         capture_output=True, check=True)
    out = set()
    for line in res.stdout.decode("utf-8").splitlines():
        s, e, a, title = line.split("\t", 3)
        out.add((int(s), int(e), int(a), norm(title)))
    return out


def fmt(o):
    s = datetime.fromtimestamp(o[0], TZ)
    return f"{s:%a %d.%m.%Y %H:%M}{' ganztags' if o[2] else ''}  {o[3]}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ics", default=os.path.join(ROOT, "tests", "data", "recurring.ics"))
    ap.add_argument("--from", dest="start", default="2026-01-01")
    ap.add_argument("--to", dest="end", default="2027-12-31")
    a = ap.parse_args()

    subprocess.run([os.path.join(ROOT, "tools", "build_host.sh")], check=True)
    tool = os.path.join(ROOT, "host", "build", "preview")
    with open(a.ics, "rb") as f:
        cal = icalendar.Calendar.from_ical(f.read())
    day, last = date.fromisoformat(a.start), date.fromisoformat(a.end)
    windows = checked = 0
    unique, bad = set(), Counter()
    while day <= last:
        start = datetime(day.year, day.month, day.day, tzinfo=TZ)
        end = start + timedelta(days=DAYS)
        ref, got = reference(cal, start, end), firmware(tool, a.ics, start, end)
        windows += 1
        checked += len(ref)
        unique |= ref
        for o in sorted(ref - got):
            bad[("fehlt", fmt(o))] += 1
        for o in sorted(got - ref):
            bad[("zuviel", fmt(o))] += 1
        day += timedelta(days=7)

    print(f"Kalender:    {os.path.relpath(a.ics, ROOT)}")
    print(f"Zeitraum:    {a.start} bis {a.end}, {windows} Fenster zu {DAYS} Tagen")
    print(f"Termine:     {len(unique)} verschiedene, {checked} Vergleiche")
    if not bad:
        print("Ergebnis:    OK, 0 Abweichungen")
        return 0
    print(f"Ergebnis:    {len(bad)} Abweichungen")
    for (kind, what), n in sorted(bad.items())[:40]:
        print(f"  {kind:6} {what}  ({n}x)")
    return 1


if __name__ == "__main__":
    sys.exit(main())
