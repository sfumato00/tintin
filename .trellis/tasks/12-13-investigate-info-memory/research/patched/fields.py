#!/usr/bin/env python3
"""Tabulate #info memory reports from raw terminal output, and diff two runs.

usage:
  fields.py table RUN.raw            one row per field, one column per report
  fields.py diff A.raw B.raw         field-by-field differences, report by report,
                                     for the fields both runs printed

Works for both the 14-field baseline report and the 17-field PR #320 report.
Reports are split on the "=== REPORT n" labels written by the p-*.tin scripts.
Also counts '#ERROR: index' and 'error: found freed' lines.
"""
import re
import sys

ESC = re.compile(rb"\x1b\][^\x07]*\x07|\x1b\[[0-9;?>#]*[A-Za-z]|\x1b[=>]|\r")
LABEL = re.compile(r"^=== REPORT (\d+)")
LINE = re.compile(r"#INFO MEMORY: ((?:STACK|ALLOC|FREED|EMPTY|DEBUG) +(?:SIZE|USED|MAX|CAP|LEN)|RELEASED|COMPACTED): (-?\d+)")
ORDER = ["STACK SIZE", "STACK MAX", "STACK CAP", "STACK LEN", "ALLOC SIZE", "ALLOC USED", "ALLOC MAX", "ALLOC LEN",
         "FREED SIZE", "FREED MAX", "FREED LEN", "EMPTY LEN", "RELEASED", "COMPACTED", "DEBUG SIZE", "DEBUG MAX", "DEBUG LEN"]


def parse(path):
    text = ESC.sub(b"", open(path, "rb").read()).decode("latin-1")
    reports = {}
    current = None
    errors = 0

    for line in text.split("\n"):
        m = LABEL.match(line)

        if m:
            current = int(m.group(1))
            reports[current] = {}
            continue

        if line.startswith("#ERROR: index") or line.startswith("error: found freed"):
            errors += 1

        m = LINE.search(line)

        if m and current is not None:
            reports[current][" ".join(m.group(1).split())] = int(m.group(2))

    return reports, errors


def table(path):
    reports, errors = parse(path)
    nums = sorted(reports)

    print("%-11s" % "field" + "".join("%12s" % ("R%d" % n) for n in nums))

    for f in ORDER:
        if any(f in reports[n] for n in nums):
            print("%-11s" % f + "".join("%12s" % reports[n].get(f, "-") for n in nums))

    print("error lines: %d" % errors)


def diff(a, b):
    ra, ea = parse(a)
    rb, eb = parse(b)
    count = 0

    if sorted(ra) != sorted(rb):
        print("report labels differ: %s vs %s" % (sorted(ra), sorted(rb)))

    for n in sorted(set(ra) & set(rb)):
        for f in ORDER:
            if f in ra[n] and f in rb[n] and ra[n][f] != rb[n][f]:
                print("R%d %-11s %12d %12d  (b - a = %d)" % (n, f, ra[n][f], rb[n][f], rb[n][f] - ra[n][f]))
                count += 1

    print("differences: %d; error lines: %d vs %d" % (count, ea, eb))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "table":
        table(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "diff":
        diff(sys.argv[2], sys.argv[3])
    else:
        sys.stderr.write(__doc__)
        sys.exit(2)
