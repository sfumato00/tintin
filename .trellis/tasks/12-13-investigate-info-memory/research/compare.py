#!/usr/bin/env python3
"""Compare what #info memory displayed with what the debugger read.

usage: compare.py OUT_PREFIX      (reads OUT_PREFIX.pty.raw and OUT_PREFIX.snapshots.jsonl
                                   written by lldb_run.py; prints a text report)

For every "#INFO MEMORY: <field>: %d" print there are three numbers:
  shown     the digits tt++ wrote to its terminal
  arg       the first variadic argument found at [sp] on entry to tintin_printf2
            (64-bit read for the long long fields, low 32 bits for the int fields)
  expected  the value recomputed from pool memory by lldb_pool.py at that stop

Expected values:
  STACK SIZE   sum of ->max over stack[0 .. stack_cap)
  ALLOC SIZE   sum of ->max over list entries not flagged FREE
  ALLOC USED   sum of ->len over the same entries (walk taken at the ALLOC SIZE stop;
               the product code computes both sums in one loop before printing either)
  FREED SIZE   sum of ->max over list[free[i]], i < free_len, entry flagged FREE
  DEBUG SIZE   debug_len * NAME_SIZE (256)
  * MAX/CAP/LEN  the matching counter in gtd->memory at that stop
"""
import json
import re
import sys

LONG_LONG_FIELDS = ("STACK SIZE", "ALLOC SIZE", "ALLOC USED", "FREED SIZE", "DEBUG SIZE")
COUNTER = {
    "STACK MAX": "stack_max", "STACK CAP": "stack_cap", "STACK LEN": "stack_len",
    "ALLOC MAX": "list_max", "ALLOC LEN": "list_len",
    "FREED MAX": "free_max", "FREED LEN": "free_len",
    "DEBUG MAX": "debug_max", "DEBUG LEN": "debug_len",
}
ZERO_CHECKS = (
    "stack_entries_bad_index_or_flags", "list_null_slots", "list_bad_index", "list_bad_flags",
    "live_strlen_mismatch", "free_array_out_of_bounds", "free_array_duplicates",
    "free_array_points_to_unflagged", "flagged_not_in_free_array",
)

ESC = re.compile(rb"\x1b\][^\x07]*\x07|\x1b\[[0-9;?>#]*[A-Za-z]|\x1b[=>]|\r")
LINE = re.compile(r"#INFO MEMORY: (STACK|ALLOC|FREED|DEBUG) +(SIZE|USED|MAX|CAP|LEN): (-?\d+)")
FMT = re.compile(r"#INFO MEMORY: (STACK|ALLOC|FREED|DEBUG) +(SIZE|USED|MAX|CAP|LEN): %d")


def main():
    prefix = sys.argv[1]

    text = ESC.sub(b"", open(prefix + ".pty.raw", "rb").read()).decode("latin-1")
    shown = [("%s %s" % (m.group(1), m.group(2)), int(m.group(3))) for m in LINE.finditer(text)]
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

    print("%-3s %-11s %12s %12s %12s  %s" % ("rep", "field", "shown", "arg", "expected", "verdict"))

    for (name, value), stop in zip(shown, info):
        m = FMT.match(stop["format"])
        field = "%s %s" % (m.group(1), m.group(2))

        if field == "STACK SIZE":
            report += 1

        if field != name:
            print("ORDER MISMATCH: shown %s vs stop %s" % (name, field))
            return 1

        c = stop["counters"]
        w = stop.get("walk")

        if field == "ALLOC SIZE":
            last_alloc_walk = w

        if field == "DEBUG SIZE":
            expected = c["debug_len"] * 256
        elif field in COUNTER:
            expected = c[COUNTER[field]]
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
        ok = (value == arg) and (expected is None or arg == expected)
        mismatches += 0 if ok else 1

        if ok:
            verdict = "match" if expected is not None else "match (shown vs arg only)"
        elif value != arg and expected is None:
            verdict = "MISMATCH: shown != arg (shown == arg - 2^32: %s)" % (value == arg - 2 ** 32)
        elif value != arg and arg == expected:
            verdict = "MISMATCH: arg == expected, shown differs (shown == arg - 2^32: %s)" % (value == arg - 2 ** 32)
        else:
            verdict = "MISMATCH"

        print("%-3d %-11s %12d %12d %12s  %s" % (report, field, value, arg, "n/a" if expected is None else expected, verdict))

    print()
    print("pool integrity at each full walk (debugger view):")
    print("%-3s %-10s %8s %8s %8s %8s %8s %10s %10s %10s %8s  %s" % (
        "rep", "at", "list_len", "live", "flagged", "free_len", "uniq", "live_max", "live_len", "freed_max", "pending", "checks"))

    report = -1
    integrity_fail = 0

    if not any("walk" in s for s in info):
        print("(no walks in this run: POOL_WALK=0, so SIZE/USED fields are compared with the argument only)")

    for stop in info:
        w = stop.get("walk")

        if w is None:
            continue

        m = FMT.match(stop["format"])
        field = "%s %s" % (m.group(1), m.group(2))

        if field == "STACK SIZE":
            report += 1

        c = stop["counters"]
        bad = [k for k in ZERO_CHECKS if w[k]]

        if w["live_count"] + w["flagged_free_count"] != c["list_len"]:
            bad.append("live+flagged!=list_len")
        if w["flagged_free_count"] != c["free_len"] or w["free_array_unique"] != c["free_len"]:
            bad.append("flagged/unique!=free_len")
        if w["flagged_free_max_sum"] != w["free_array_max_sum"]:
            bad.append("flagged_max_sum!=free_array_max_sum")

        integrity_fail += 1 if bad else 0

        print("%-3d %-10s %8d %8d %8d %8d %8d %10d %10d %10d %8d  %s" % (
            report, field, c["list_len"], w["live_count"], w["flagged_free_count"], c["free_len"], w["free_array_unique"],
            w["live_max_sum"], w["live_len_sum"], w["free_array_max_sum"], c["dispose_list_used"],
            "all pass" if not bad else "FAIL: " + ", ".join(bad)))

    print()
    print("columns: live = entries not flagged FREE; flagged = entries flagged FREE; uniq = distinct indices in free[0..free_len);")
    print("         pending = gtd->dispose_list->used (nodes waiting for memory_update)")
    print("checks:  entry->index == slot, flags are LIST or LIST|FREE, no NULL slots, strlen == ->len for live entries")
    print("         (max != 257 only, as in do_info), free[] in bounds / no duplicates / every target flagged FREE,")
    print("         every flagged entry present in free[], live + flagged == list_len, flagged == uniq == free_len")
    print()
    print("RESULT: %d of %d displayed values differ from the debugger; %d integrity failures" % (mismatches, len(shown), integrity_fail))

    return 1 if mismatches or integrity_fail else 0


if __name__ == "__main__":
    sys.exit(main())
