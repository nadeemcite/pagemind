#!/usr/bin/env python3
"""Reference reading stats from /.crosspoint/reading_sessions.jsonl.

Independent of the firmware code, used to check it (planning/reading-stats.md).
Usage: reading_stats_ref.py LOG.jsonl [--now UNIX] [--tz MINUTES]
Without --now/--tz it uses this computer's clock and time zone.
"""
import argparse
import datetime as dt
import json
import sys
import time

MIN_START = 946684800
MIN_SECONDS = 10
MAX_SECONDS = 7 * 86400
STREAK_MIN_SECONDS = 60
FINISHED_BP = 9800


def local_day(unix_time, tz_minutes):
    return (unix_time + tz_minutes * 60) // 86400


def summarize(lines, now, tz):
    days = {}
    total = sessions = 0
    finished = set()
    for raw in lines:
        try:
            entry = json.loads(raw)
        except ValueError:
            continue
        if not isinstance(entry, dict):
            continue
        start, secs = entry.get("start"), entry.get("secs")
        if type(start) is not int or type(secs) is not int:
            continue
        if start < MIN_START or not MIN_SECONDS <= secs <= MAX_SECONDS:
            continue
        tz_entry = max(-720, min(840, entry.get("tz", 0) if type(entry.get("tz", 0)) is int else 0))
        total += secs
        sessions += 1
        day = local_day(start, tz_entry)
        days[day] = days.get(day, 0) + secs
        path = entry.get("path") or ""
        to = entry.get("to", 0) if type(entry.get("to", 0)) is int else 0
        if path and min(max(to, 0), 10000) >= FINISHED_BP:
            finished.add(path)

    def on(day):
        return min(days.get(day, 0), 65535)

    counted = sorted(d for d in days if on(d) >= STREAK_MIN_SECONDS)
    longest = run = 0
    prev = None
    for d in counted:
        run = run + 1 if prev is not None and d == prev + 1 else 1
        longest = max(longest, run)
        prev = d

    today = local_day(now, tz)
    date = dt.date(1970, 1, 1) + dt.timedelta(days=today)
    week_start = today - date.weekday()
    month_start = today - (date.day - 1)
    d = today if on(today) >= STREAK_MIN_SECONDS else today - 1
    streak = 0
    while on(d) >= STREAK_MIN_SECONDS:
        streak += 1
        d -= 1
    return {
        "sessions": sessions,
        "total": total,
        "today": on(today),
        "week": sum(on(x) for x in range(week_start, today + 1)),
        "month": sum(on(x) for x in range(month_start, today + 1)),
        "streak": streak,
        "longest": max(longest, streak),
        "finished": len(finished),
        "last7": [on(today - 6 + i) for i in range(7)],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("log")
    parser.add_argument("--now", type=int, default=int(time.time()))
    parser.add_argument("--tz", type=int, default=None, help="UTC offset in minutes")
    args = parser.parse_args()
    tz = args.tz
    if tz is None:
        tz = int(dt.datetime.now().astimezone().utcoffset().total_seconds() // 60)
    with open(args.log, encoding="utf-8", errors="replace") as f:
        result = summarize(f.read().splitlines(), args.now, tz)
    json.dump(result, sys.stdout)
    print()


if __name__ == "__main__":
    main()
