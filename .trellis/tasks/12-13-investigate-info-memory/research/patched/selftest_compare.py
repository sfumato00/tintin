#!/usr/bin/env python3
"""Negative test for compare.py: corrupt copies of a real run and check that every corruption is reported.

usage: selftest_compare.py OUT_PREFIX SCRATCH_DIR

OUT_PREFIX is a real patched lldb run (.pty.raw + .snapshots.jsonl) that compares clean.
Each case below writes a modified copy into SCRATCH_DIR, runs compare.py on it and
expects a non-zero exit plus the named failure text. The real run is not modified.
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def stops(prefix):
    return [json.loads(l) for l in open(prefix + ".snapshots.jsonl")]


def last_with(recs, tag):
    for i in range(len(recs) - 1, -1, -1):
        if tag in recs[i]["format"] and "walk" in recs[i]:
            return i
    raise SystemExit("no stop with %s" % tag)


def mutate_empty(recs):
    recs[last_with(recs, "EMPTY  LEN")]["counters"]["empty"] += 1


def mutate_low(recs):
    recs[last_with(recs, "EMPTY  LEN")]["walk"]["free_below_low_not_null"] = 1


def mutate_free_full(recs):
    recs[last_with(recs, "FREED SIZE")]["counters"]["free_full"] -= 1


def mutate_null_not_queued(recs):
    recs[last_with(recs, "ALLOC SIZE")]["walk"]["null_slots_not_in_free_array"] = 1


def mutate_released_down(recs):
    recs[-1]["counters"]["released"] -= 1


def mutate_vararg(recs):
    i = last_with(recs, "FREED SIZE")
    recs[i]["vararg0_raw64_signed"] += 1


CASES = [
    ("empty counter off by one", mutate_empty, "null_slots!=empty"),
    ("non-NULL target below free_low", mutate_low, "free_below_low_not_null"),
    ("free_full off by one", mutate_free_full, "flagged/nonnull_targets!=free_full"),
    ("NULL slot missing from free[]", mutate_null_not_queued, "null_slots_not_in_free_array"),
    ("released decreases", mutate_released_down, "monotonicity failures"),
    ("printer argument differs from display", mutate_vararg, "MISMATCH"),
]


def main():
    prefix, scratch = sys.argv[1], sys.argv[2]
    os.makedirs(scratch, exist_ok=True)

    clean = subprocess.run([sys.executable, os.path.join(HERE, "compare.py"), prefix], capture_output=True, text=True)
    print("clean run: exit %d, %s" % (clean.returncode, clean.stdout.strip().splitlines()[-1]))
    failed = 0

    for name, fn, needle in CASES:
        recs = stops(prefix)
        fn(recs)
        out = os.path.join(scratch, "case")
        shutil.copy(prefix + ".pty.raw", out + ".pty.raw")

        with open(out + ".snapshots.jsonl", "w") as f:
            for r in recs:
                f.write(json.dumps(r, sort_keys=True) + "\n")

        res = subprocess.run([sys.executable, os.path.join(HERE, "compare.py"), out], capture_output=True, text=True)
        caught = res.returncode != 0 and needle in res.stdout
        failed += 0 if caught else 1
        print("%-40s exit %d  %s" % (name, res.returncode, "caught" if caught else "NOT CAUGHT"))

    print("SELFTEST: %d of %d corruptions not caught" % (failed, len(CASES)))

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
