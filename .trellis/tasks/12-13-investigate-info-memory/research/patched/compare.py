#!/usr/bin/env python3
"""Compare what #info memory displayed with what the debugger read (PR #320 build).

usage: compare.py OUT_PREFIX      (reads OUT_PREFIX.pty.raw and OUT_PREFIX.snapshots.jsonl
                                   written by patched/lldb_run.py; prints a text report)

Port of ../compare.py (round 1) for 17 fields per report.

For every "#INFO MEMORY: <field>: %d / %lld" print there are three numbers:
  shown     the digits tt++ wrote to its terminal
  arg       the first variadic argument found at [sp] on entry to tintin_printf2
            (64-bit read for the long long fields, low 32 bits for the int fields)
  expected  the value recomputed from pool memory by patched/lldb_pool.py at that stop

Expected values:
  STACK SIZE   sum of ->max over stack[0 .. stack_cap)
  ALLOC SIZE   sum of ->max over non-NULL list entries not flagged FREE
  ALLOC USED   sum of ->len over the same entries (walk taken at the ALLOC SIZE stop;
               the product code computes both sums in one loop before printing either)
  FREED SIZE   sum of ->max over non-NULL list[free[i]], i < free_len, flagged FREE
  EMPTY LEN    gtd->memory->empty, and separately the NULL slots counted by the walk
               taken at the same stop
  DEBUG SIZE   debug_len * NAME_SIZE (256)
  RELEASED, COMPACTED and every MAX/CAP/LEN: the matching counter in gtd->memory at that stop

Patched invariants checked at every walk (design.md, round 2):
  empty == NULL slots in list[0 .. list_len)
  free_full == non-NULL targets in free[0 .. free_len) == entries flagged FREE
  every NULL slot index appears exactly once in free[]
  free[0 .. free_low) point only to NULL slots; free[free_low .. free_len) only to non-NULL ones
  entry->index == slot for every non-NULL entry
  free_len == free_full + NULL targets in free[]
  plus the round 1 checks that still apply.
Across all stops: released and compacted never decrease.
"""
import json
import re
import sys

LONG_LONG_FIELDS = ("STACK SIZE", "ALLOC SIZE", "ALLOC USED", "FREED SIZE", "DEBUG SIZE", "RELEASED", "COMPACTED")
COUNTER = {
    "STACK MAX": "stack_max", "STACK CAP": "stack_cap", "STACK LEN": "stack_len",
    "ALLOC MAX": "list_max", "ALLOC LEN": "list_len",
    "FREED MAX": "free_max", "FREED LEN": "free_len",
    "EMPTY LEN": "empty", "RELEASED": "released", "COMPACTED": "compacted",
    "DEBUG MAX": "debug_max", "DEBUG LEN": "debug_len",
}
ZERO_CHECKS = (
    "stack_entries_bad_index_or_flags", "list_bad_index", "list_bad_flags",
    "live_strlen_mismatch", "free_array_out_of_bounds", "free_array_duplicates",
    "free_array_points_to_unflagged", "flagged_not_in_free_array",
    "free_below_low_not_null", "free_above_low_null", "null_slots_not_in_free_array",
)

ESC = re.compile(rb"\x1b\][^\x07]*\x07|\x1b\[[0-9;?>#]*[A-Za-z]|\x1b[=>]|\r")
NAME = r"((?:STACK|ALLOC|FREED|EMPTY|DEBUG) +(?:SIZE|USED|MAX|CAP|LEN)|RELEASED|COMPACTED)"
LINE = re.compile(r"#INFO MEMORY: " + NAME + r": (-?\d+)")
FMT = re.compile(r"#INFO MEMORY: " + NAME + r": %(?:d|lld)$")


def norm(name):
    return " ".join(name.split())


def check_walk(c, w):
    bad = [k for k in ZERO_CHECKS if w[k]]

    if w["live_count"] + w["flagged_free_count"] + w["list_null_slots"] != c["list_len"]:
        bad.append("live+flagged+null!=list_len")
    if w["list_null_slots"] != c["empty"]:
        bad.append("null_slots!=empty")
    if not (w["flagged_free_count"] == w["free_array_nonnull_targets"] == c["free_full"]):
        bad.append("flagged/nonnull_targets!=free_full")
    if w["free_array_null_targets"] != w["list_null_slots"]:
        bad.append("null_targets!=null_slots")
    if c["free_len"] != c["free_full"] + w["free_array_null_targets"]:
        bad.append("free_len!=free_full+null_targets")
    if w["free_array_unique"] != c["free_len"]:
        bad.append("unique!=free_len")
    if w["flagged_free_max_sum"] != w["free_array_max_sum"]:
        bad.append("flagged_max_sum!=free_array_max_sum")
    if not (0 <= c["free_low"] <= c["free_len"]):
        bad.append("free_low out of [0, free_len]")
    if not (c["list_len"] < c["list_max"]):
        bad.append("list_len>=list_max")
    if not (c["free_len"] <= c["free_max"]):
        bad.append("free_len>free_max")

    return bad


def main():
    prefix = sys.argv[1]

    text = ESC.sub(b"", open(prefix + ".pty.raw", "rb").read()).decode("latin-1")
    shown = [(norm(m.group(1)), int(m.group(2))) for m in LINE.finditer(text)]
    other = [l for l in text.split("\n") if l.startswith("#ERROR: index") or l.startswith("error: found freed")]

    stops = [json.loads(l) for l in open(prefix + ".snapshots.jsonl")]
    info = [s for s in stops if FMT.match(s["format"])]
    extra = [s for s in stops if not FMT.match(s["format"])]

    print("prefix: %s" % prefix)
    print("displayed #INFO MEMORY values: %d, tintin_printf2 stops with a #INFO MEMORY field: %d" % (len(shown), len(info)))
    print("'#ERROR: index' / 'error: found freed' lines displayed: %d, such formats seen at the breakpoint: %d" % (len(other), len(extra)))
    print("stops not at the first instruction of tintin_printf2: %d" % sum(1 for s in stops if not s["at_function_entry"]))
    print("memory read failures: %d" % sum(s["memory_read_failures"] for s in stops))
    print("longest stop: %.3fs, total stopped: %.3fs" % (max(s["stop_seconds"] for s in stops), sum(s["stop_seconds"] for s in stops)))
    print()

    if len(shown) != len(info):
        print("COUNT MISMATCH between displayed lines and breakpoint stops; no pairing attempted")
        return 1

    mismatches = 0
    last_alloc_walk = None
    report = -1
    t0 = stops[0]["wall"] if stops else 0

    print("%-3s %-11s %12s %12s %12s  %s" % ("rep", "field", "shown", "arg", "expected", "verdict"))

    for (name, value), stop in zip(shown, info):
        field = norm(FMT.match(stop["format"]).group(1))

        if field == "STACK SIZE":
            report += 1

        if field != name:
            print("ORDER MISMATCH: shown %s vs stop %s" % (name, field))
            return 1

        c = stop["counters"]
        w = stop.get("walk")
        expected2 = None

        if field == "ALLOC SIZE":
            last_alloc_walk = w

        if field == "DEBUG SIZE":
            expected = c["debug_len"] * 256
        elif field in COUNTER:
            expected = c[COUNTER[field]]

            if field == "EMPTY LEN" and w is not None:
                expected2 = w["list_null_slots"]
        elif field == "ALLOC USED":
            expected = last_alloc_walk["live_len_sum"] if last_alloc_walk else None
        elif w is None:
            expected = None  # run made with POOL_WALK=0
        elif field == "STACK SIZE":
            expected = w["stack_max_sum"]
        elif field == "ALLOC SIZE":
            expected = w["live_max_sum"]
        else:
            expected = w["free_array_max_sum"]

        arg = stop["vararg0_raw64_signed"] if field in LONG_LONG_FIELDS else stop["vararg0_low32_signed"]
        ok = (value == arg) and (expected is None or arg == expected) and (expected2 is None or arg == expected2)
        mismatches += 0 if ok else 1

        if ok:
            verdict = "match" if expected is not None else "match (shown vs arg only)"

            if expected2 is not None:
                verdict += " (NULL slots walked: %d)" % expected2
        elif value != arg:
            verdict = "MISMATCH: shown != arg (shown == arg - 2^32: %s)" % (value == arg - 2 ** 32)
        else:
            verdict = "MISMATCH: arg %d, expected %s, NULL slots walked %s" % (arg, expected, expected2)

        print("%-3d %-11s %12d %12d %12s  %s" % (report, field, value, arg, "n/a" if expected is None else expected, verdict))

    print()
    print("patch counters at each EMPTY LEN stop (t = seconds since the first stop):")
    print("%-3s %8s %8s %8s %8s %8s %8s %10s %10s %13s %8s" % (
        "rep", "t", "list_len", "free_len", "freefull", "free_low", "empty", "released", "compacted", "last_compact", "pending"))

    report = -1

    for stop in info:
        field = norm(FMT.match(stop["format"]).group(1))

        if field == "STACK SIZE":
            report += 1

        if field != "EMPTY LEN":
            continue

        c = stop["counters"]

        print("%-3d %8.2f %8d %8d %8d %8d %8d %10d %10d %13d %8d" % (
            report, stop["wall"] - t0, c["list_len"], c["free_len"], c["free_full"], c["free_low"], c["empty"],
            c["released"], c["compacted"], c["last_compact"], c["dispose_list_used"]))

    print()
    print("pool integrity at each full walk (debugger view):")
    print("%-3s %-10s %8s %8s %8s %8s %8s %8s %8s %10s %10s %10s  %s" % (
        "rep", "at", "list_len", "live", "flagged", "null", "free_len", "nulltgt", "uniq", "live_max", "live_len", "freed_max", "checks"))

    report = -1
    integrity_fail = 0

    if not any("walk" in s for s in info):
        print("(no walks in this run: POOL_WALK=0, so SIZE/USED fields are compared with the argument only)")

    for stop in info:
        w = stop.get("walk")
        field = norm(FMT.match(stop["format"]).group(1))

        if field == "STACK SIZE":
            report += 1

        if w is None:
            continue

        c = stop["counters"]
        bad = check_walk(c, w)

        integrity_fail += 1 if bad else 0

        print("%-3d %-10s %8d %8d %8d %8d %8d %8d %8d %10d %10d %10d  %s" % (
            report, field, c["list_len"], w["live_count"], w["flagged_free_count"], w["list_null_slots"], c["free_len"],
            w["free_array_null_targets"], w["free_array_unique"], w["live_max_sum"], w["live_len_sum"], w["free_array_max_sum"],
            "all pass" if not bad else "FAIL: " + ", ".join(bad)))

    monotonic_fail = 0
    prev = None

    for stop in stops:
        c = stop["counters"]

        if prev is not None and (c["released"] < prev["released"] or c["compacted"] < prev["compacted"]):
            monotonic_fail += 1

        prev = c

    print()
    print("columns: live = non-NULL entries not flagged FREE; flagged = entries flagged FREE; null = NULL list slots;")
    print("         nulltgt = free[] entries pointing at a NULL slot; uniq = distinct indices in free[0..free_len)")
    print("checks:  entry->index == slot, flags are LIST or LIST|FREE, strlen == ->len for live entries (max != 257),")
    print("         free[] in bounds / no duplicates / non-NULL targets flagged FREE, every flagged entry and every NULL slot")
    print("         in free[], free[0..free_low) NULL only, free[free_low..free_len) non-NULL only,")
    print("         null == empty, flagged == non-NULL targets == free_full, free_len == free_full + nulltgt,")
    print("         live + flagged + null == list_len, list_len < list_max, free_len <= free_max")
    print("released/compacted decreasing between consecutive stops: %d" % monotonic_fail)
    print()
    print("RESULT: %d of %d displayed values differ from the debugger; %d integrity failures; %d monotonicity failures" % (
        mismatches, len(shown), integrity_fail, monotonic_fail))

    return 1 if mismatches or integrity_fail or monotonic_fail else 0


if __name__ == "__main__":
    sys.exit(main())
