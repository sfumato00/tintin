#!/usr/bin/env python3
"""Split the difference between two lldb_dump.py outputs by kind of string.

usage: dump_classify.py A.snapshots.jsonl B.snapshots.jsonl

Live entries are compared as a multiset of (max, len, text). Each entry that is only in A or only in B
is put into one of three classes:
  display    text, minus "\\e[0m", is empty or starts with "#INFO MEMORY:" or "=== REPORT" (printed lines)
  timestamp  text is only digits and dots (the $now value and #delay due times, which change every run)
  other      anything else
For each class it prints the entry count and the sums of max and len on each side, then B - A.
"""
import collections
import json
import re
import sys


def load(path):
    lines = [json.loads(l) for l in open(path)]
    return lines[0], [e for e in lines[1:]]


def kind(text):
    t = text.replace("\x1b[0m", "")

    if t == "" or t.startswith("#INFO MEMORY:") or t.startswith("=== REPORT"):
        return "display"
    if re.fullmatch(r"[0-9.]+", t):
        return "timestamp"
    return "other"


ha, a = load(sys.argv[1])
hb, b = load(sys.argv[2])
ca = collections.Counter((e["max"], e["len"], e["text"]) for e in a)
cb = collections.Counter((e["max"], e["len"], e["text"]) for e in b)
only_a, only_b = ca - cb, cb - ca

print("A total: live %d, sum max %d, sum len %d" % (len(a), sum(e["max"] for e in a), sum(e["len"] for e in a)))
print("B total: live %d, sum max %d, sum len %d" % (len(b), sum(e["max"] for e in b), sum(e["len"] for e in b)))

for k in ("display", "timestamp", "other"):
    ea = [x for x in only_a.elements() if kind(x[2]) == k]
    eb = [x for x in only_b.elements() if kind(x[2]) == k]
    sa = (sum(x[0] for x in ea), sum(x[1] for x in ea))
    sb = (sum(x[0] for x in eb), sum(x[1] for x in eb))
    print("%-9s only in A: %3d (max %6d, len %6d)  only in B: %3d (max %6d, len %6d)  B - A: max %+d, len %+d" % (
        k, len(ea), sa[0], sa[1], len(eb), sb[0], sb[1], sb[0] - sa[0], sb[1] - sa[1]))

    if k == "other":
        for x in ea[:5]:
            print("  other in A: %r" % ((x[0], x[1], x[2][:80]),))
        for x in eb[:5]:
            print("  other in B: %r" % ((x[0], x[1], x[2][:80]),))
