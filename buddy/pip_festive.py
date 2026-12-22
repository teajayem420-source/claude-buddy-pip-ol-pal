"""Which festive day (if any) it is, from pip-festive.json. Used by desktop Pip and the status line (Mac, Linux)."""
import datetime


def easter(y):   # Gregorian Easter Sunday (Meeus/Jones/Butcher)
    a, b, c = y % 19, y // 100, y % 100
    d, e, f = b // 4, b % 4, (b + 8) // 25
    g = (b - f + 1) // 3
    h = (19 * a + b - d - g + 15) % 30
    i, k = c // 4, c % 4
    l = (32 + 2 * e + 2 * i - h - k) % 7
    m = (a + 11 * h + 22 * l) // 451
    return datetime.date(y, (h + l - 7 * m + 114) // 31, (h + l - 7 * m + 114) % 31 + 1)


def festive_today(events, today=None):
    """every event happening today (some years two overlap, like Hanukkah and Christmas)"""
    today = today or datetime.date.today()
    hits = []
    for ev in events:
        w = ev.get("when", {})
        days = max(1, int(w.get("days") or 1))
        starts = []
        for y in (today.year - 1, today.year):
            if w.get("every"):
                mm, dd = (int(v) for v in w["every"].split("-"))
                try:
                    starts.append(datetime.date(y, mm, dd))
                except ValueError:
                    pass
            if w.get("easter") is not None:
                starts.append(easter(y) + datetime.timedelta(days=int(w["easter"])))
        for s in w.get("dates") or []:
            starts.append(datetime.date(*(int(v) for v in s.split("-"))))
        if any(s <= today < s + datetime.timedelta(days=days) for s in starts):
            hits.append(ev)
    return hits
