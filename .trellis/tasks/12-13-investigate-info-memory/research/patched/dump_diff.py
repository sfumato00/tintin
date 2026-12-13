#!/usr/bin/env python3
"""Diff two lldb_dump.py outputs (live list entries at one stop), slot by slot.

usage: dump_diff.py [--multiset] A.snapshots.jsonl B.snapshots.jsonl

--multiset compares the live entries as a multiset of (max, len, text), ignoring the
slot number. Use it after a compaction, which renumbers the slots.
"""
import collections
import json
import sys


def load(path):
    lines = [json.loads(l) for l in open(path)]
    return lines[0], {e["slot"]: e for e in lines[1:]}


multiset = sys.argv[1] == "--multiset"
args = sys.argv[2:] if multiset else sys.argv[1:]
ha, a = load(args[0])
hb, b = load(args[1])
print("A: %s list_len %d live %d sum max %d sum len %d" % (ha["format"], ha["list_len"], len(a), sum(e["max"] for e in a.values()), sum(e["len"] for e in a.values())))
print("B: %s list_len %d live %d sum max %d sum len %d" % (hb["format"], hb["list_len"], len(b), sum(e["max"] for e in b.values()), sum(e["len"] for e in b.values())))

if multiset:
    ca = collections.Counter((e["max"], e["len"], e["text"]) for e in a.values())
    cb = collections.Counter((e["max"], e["len"], e["text"]) for e in b.values())

    for k in sorted((ca - cb).elements()):
        print("only in A: %r" % (k[:2] + (k[2][:100],),))
    for k in sorted((cb - ca).elements()):
        print("only in B: %r" % (k[:2] + (k[2][:100],),))
    sys.exit(0)

for s in sorted(set(a) | set(b)):
    x, y = a.get(s), b.get(s)

    if x is None or y is None or (x["max"], x["len"], x["text"]) != (y["max"], y["len"], y["text"]):
        print("slot %d" % s)
        print("  A: %r" % ((None if x is None else (x["max"], x["len"], x["text"][:100])),))
        print("  B: %r" % ((None if y is None else (y["max"], y["len"], y["text"][:100])),))
