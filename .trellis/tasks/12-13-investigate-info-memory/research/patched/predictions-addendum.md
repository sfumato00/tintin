# Predictions addendum (written after the main runs, before the three cases below)

- `predictions.md` is unchanged. This addendum covers three cases added after review of the main results. It was written, and its hash recorded in `build/predictions-addendum.sha256`, before any of these scripts was run on any binary.
- Why the cases were added:
  - In the main runs the compaction condition `empty > list_len / 2` never decided the outcome. Every case was decided either by `empty >= 65536` or by the 10 s gate.
  - The debugger runs of `p-gate` showed a delayed report running before cleanup even though the clock had been refreshed.

## p-half-hold and p-half-pass (the `empty > list_len / 2` condition)

- Setup: G global variables (`#variable {g$cnt} {x}`) stay live, then the usual 20,000-call burst. Assumption: each global holds 4 pool strings, like a `#local` node. R1 checks this.
- Expected ALLOC LEN at R1: about 237 + 4G + 80,000. At R2 the release is 80,000 - 4,096 = 75,904, which is at least 65,536, and the first compaction is not gated.
- p-half-hold, G = 20,000:
  - ALLOC LEN at R1 is about 160,241, so `list_len / 2` is about 80,120, and 75,904 is not greater than that. No compaction.
  - R2: RELEASED 75,904, EMPTY LEN 75,904, COMPACTED 0. ALLOC LEN and ALLOC MAX unchanged from R1 (about 160,24x and 262,144).
  - R3: COMPACTED 0. RELEASED and EMPTY LEN up by at most 4 (R2 delay node).
- p-half-pass, G = 15,000:
  - ALLOC LEN at R1 is about 140,241, so `list_len / 2` is about 70,120, and 75,904 is greater. Compaction.
  - R2: RELEASED 75,904, COMPACTED 1, EMPTY LEN 0.
  - ALLOC LEN = R1 value - 75,904 + the entries added between R1 and the cleanup, about 64,3xx. ALLOC MAX 65,536 (pow2 > 64,3xx + 1). FREED LEN 4,096, FREED MAX 8,192.
- If R1 shows that a global does not hold 4 pool strings, the threshold side is decided by the measured R1 ALLOC LEN instead. The rule stays the same: compaction if and only if 75,904 > list_len / 2.

## p-backtoback (a delay whose body outlasts the gap to the next delay)

- Source, P1 tree, same as the baseline:
  - `delay_update()` fires only delays with `val64 <= gtd->utime`, where `gtd->utime` is read once at the start of the pulse.
  - It runs every pulse. `memory_update()` runs every 10th pulse, later in the pulse than `delay_update()`.
- Script: `#format {now} {%U}`, then `#delay {1}` with 1,000,000 calls (about 2 s in round 1), then `#delay {2}` with a report.
- Prediction: the +2 s delay becomes due while the +1 s body runs. It fires on the first pulse after the body returns. That is before cleanup unless the pulse in which the body ran was itself a memory pulse, so about 9 in 10 runs.
  - P1, pre-cleanup outcome: FREED LEN 0, EMPTY LEN 0, RELEASED 0, COMPACTED 0, ALLOC LEN about 4,000,2xx.
  - P1, cleanup outcome (about 1 in 10): RELEASED about 3,995,904, COMPACTED 1.
  - B0, pre-cleanup outcome: FREED LEN 0.
- This happens with a fresh clock, so `#format {now} {%U}` does not prevent it.
