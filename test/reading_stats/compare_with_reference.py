#!/usr/bin/env python3
"""Compares ReadingStatsDump (C++) with scripts/reading_stats_ref.py on generated logs.

Usage: compare_with_reference.py DUMP_BINARY REF_SCRIPT WORK_DIR
Logs stay inside the C++ engine's limits (512-day window, 1024 finished books),
where both must agree exactly.
"""
import json
import os
import random
import subprocess
import sys

DAY0 = 1796169600  # 2026-12-02 00:00 UTC
DOC = "0123456789abcdef0123456789abcdef"
ZONES = [0, 420, 330, -300, -480, 60, 840, -720]


def make_log(rng, n):
    lines = []
    span = rng.choice([7, 30, 120, 400])
    for _ in range(n):
        start = DAY0 - rng.randrange(span) * 86400 + rng.randrange(86400)
        entry = {
            "doc": DOC,
            "start": start,
            "secs": rng.choice([5, 20, 45, 61, 300, 1800, 7200]),
            "tz": rng.choice(ZONES),
            "from": 0,
            "to": rng.choice([0, 1500, 5000, 9799, 9800, 10000]),
            "title": "T",
            "path": "/b%d.epub" % rng.randrange(40),
        }
        if rng.random() < 0.05:
            entry.pop("path")
        lines.append(json.dumps(entry))
        if rng.random() < 0.03:
            lines.append(rng.choice(["garbage", '{"start":1}', "{", "[]"]))
    return lines


def main():
    dump, ref, work = sys.argv[1:4]
    os.makedirs(work, exist_ok=True)
    rng = random.Random(20261203)
    failures = 0
    for case in range(60):
        lines = make_log(rng, rng.choice([1, 5, 50, 400]))
        path = os.path.join(work, "case%d.jsonl" % case)
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
        now = DAY0 + rng.randrange(86400) + rng.choice([0, 86400, 2 * 86400])
        tz = rng.choice(ZONES)
        a = json.loads(subprocess.check_output([dump, path, str(now), str(tz)]))
        b = json.loads(subprocess.check_output([sys.executable, ref, path, "--now", str(now), "--tz", str(tz)]))
        if a != b:
            failures += 1
            print("case %d differs (now=%d tz=%d)\n  c++: %s\n  ref: %s" % (case, now, tz, a, b))
    print("%d/60 cases match" % (60 - failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
