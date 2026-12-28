"""Summarise marked-car traces only. Reads the server log without sending commands."""
import argparse
from collections import Counter, defaultdict
import math
import re
from statistics import median

TRACE = re.compile(
    r"^(\d\d:\d\d:\d\d) drive: (.+?) in (\w+_HW\w*) at (-?\d+) (-?\d+), "
    r"route (\d+)/(\d+), .*? err ([-.\d]+), moved .*?stuck (\d+), "
    r"off the line ([.\d]+) m, speed ([.\d]+), (road map|drawn route)"
)
LEVEL = re.compile(r"^(\d\d:\d\d:\d\d) level: (\S+)")


def report(level, start, rows):
    if not rows:
        print(level, start, "no marked-car traces")
        return
    speeds = [float(r[10]) for r in rows]
    print(f"{level} {start} to last sample {rows[-1][0]}  n={len(rows)}"
          f"  median={median(speeds):.2f} m/s  <2={sum(v < 2 for v in speeds)}"
          f"  >=12={sum(v >= 12 for v in speeds)}"
          f"  yaw>90={sum(abs(float(r[7])) > math.pi/2 for r in rows)}"
          f"  stuck>0={sum(int(r[8]) > 0 for r in rows)}")
    print("  sources", dict(Counter(r[11] for r in rows)))
    stationary = defaultdict(list)
    for r in rows:
        if float(r[10]) == 0:
            stationary[r[1:5]].append(r)
    if stationary:
        ((_, vehicle, x, z), hits) = max(stationary.items(), key=lambda item: len(item[1]))
        print(f"  most repeated zero speed: {vehicle} at ({x},{z}) x{len(hits)}"
              f"  first={hits[0][0]} last={hits[-1][0]}"
              f"  route sizes={sorted({int(r[6]) for r in hits})}"
              f"  stuck>0={sum(int(r[8]) > 0 for r in hits)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=argparse.FileType("r", encoding="utf-8", errors="replace"))
    args = parser.parse_args()
    start, level, rows = "", "", []
    for line in args.log:
        if match := LEVEL.match(line):
            if level.endswith("_Hotwire0"):
                report(level, start, rows)
            start, level = match.groups()
            rows = []
        elif level.endswith("_Hotwire0") and (match := TRACE.match(line)):
            rows.append(match.groups())
    if level.endswith("_Hotwire0"):
        report(level, start, rows)


if __name__ == "__main__":
    main()
