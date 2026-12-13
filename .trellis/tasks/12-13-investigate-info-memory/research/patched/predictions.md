# Predictions for the PR #320 build (written before any patched run)

- Written after building P1, P2 and L1 and before running any `p-*.tin` script on any binary.
- Derived only from reading the patch (`build/pr320.patch`) and the baseline source. They are predictions, not results. Actual values are recorded in `findings-patched.md`, not here. This file is not edited after the first run.
- "B0" means the unmodified round 1 baseline binary (sha256 prefix `2d1771d59181`) running the same `p-*.tin` script. The p-scripts refresh the clock with `#format {now} {%U}` before their delays, so round 1 output is not a field-by-field control for them.
- Report numbers refer to the `=== REPORT n` labels in each script.

## Source facts the predictions rest on

- `str_pool_release()` runs at the end of every `memory_update()`, after the dispose list is emptied. `memory_update()` first runs at 0.18 s and then every 0.1 s.
- Release returns at once unless `free_full > 4096`. Otherwise it frees the bottom part of the free queue `free[free_low .. free_len - 4096)`, sets those list slots to NULL, and counts them in `empty` and `released`. The 4096 newest freed entries are kept.
- Compaction runs only inside a release that released at least one entry, and only if all three hold: `empty >= 65536`, `empty > list_len / 2`, and `time(NULL) - last_compact >= 10`. `last_compact` starts at 0, so the first eligible release always compacts. `time()` has one-second resolution, so the gate is really 9 to 10 s.
- Compaction drops the NULL slots, renumbers the entries, rebuilds `free[]` in ascending index order and shrinks the arrays: `list_max = pow2 > list_len + 1`, `free_max = pow2 > free_len + 1`, minimum 2048. `empty = 0`, `free_low = 0`.
- A NULL slot popped from the free queue is refilled with `calloc(size + 1)`, `empty--`. The normal reuse path reallocates to exactly `size + 1`. So the live entries' `max` and `len` do not depend on whether the slot was NULL.
- Every fired `#delay` node goes to the dispose list (`delete_index_list` -> `delete_node` -> `insert_index_list(gtd->dispose_list, ...)`) and its disposal calls `str_free` 4 times (`dispose_node`, `src/data.c`). So each delayed report adds 4 frees at the next `memory_update`, after the report has printed. This scaffolding can push `free_full` above 4096 and trigger a release.
- One `#local` call holds 4 pool strings. N calls give 4N frees at the first `memory_update` after the loop. The pool before any workload holds about 237 list entries (round 1).

## Rules for every case and every report (P1 vs B0)

- G1. STACK SIZE, STACK MAX, STACK CAP, STACK LEN, DEBUG SIZE, DEBUG MAX and DEBUG LEN equal B0.
- G2. ALLOC SIZE and ALLOC USED equal B0. Release frees only entries flagged FREE, and a refilled NULL slot gets the same `max` as a reused one.
- G3. Until the first compaction, ALLOC LEN, ALLOC MAX, FREED LEN and FREED MAX equal B0. NULL slots stay in the list and in the free queue.
- G4. FREED SIZE equals B0 while RELEASED is 0. After a release it is lower than B0, because only the non-NULL entries in the queue are summed.
- G5. EMPTY LEN = RELEASED - NULL slots refilled - NULL slots removed by compaction. It is 0 right after a compaction.
- G6. No `#ERROR: index` and no `error: found freed memory not marked as free.` line.
- G7. Every patched invariant in `design.md` holds at every debugger walk. RELEASED and COMPACTED never decrease.
- Risk to G1 to G3: the patched report prints 3 more lines than B0. If printing a line allocates or frees pool strings, later reports could differ from B0 by a few entries or bytes for that reason alone. Any such difference is to be traced before it is called a defect.

## p-control (idle)

- R0 to R3: EMPTY LEN 0, RELEASED 0, COMPACTED 0.
- All 14 shared fields equal B0. The only frees are delay nodes (4 each), far below 4096.

## p-below-keep (1,000 calls, 4,000 frees)

- R0, R1: as p-control. R1 is before cleanup, so FREED LEN 0.
- R2: 4,000 frees, plus nothing else before the first `memory_update`. `free_full` is about 4,000 and at most 4,096, so nothing is released. EMPTY LEN 0, RELEASED 0, COMPACTED 0. FREED LEN about 4,000, equal to B0.
- R3: the R2 delay node adds 4 frees, so `free_full` is about 4,004. Still no release. Margin: about 92 frees.
- All 14 shared fields equal B0.

## p-release-nocompact (5,000 calls, 20,000 frees)

- R0, R1: as p-control.
- R2: RELEASED = 20,000 - 4,096 = 15,904. EMPTY LEN 15,904. COMPACTED 0, because 15,904 < 65,536.
  - ALLOC LEN, ALLOC MAX, FREED LEN, FREED MAX equal B0 (ALLOC LEN about 20,249, FREED LEN about 20,000).
  - FREED SIZE lower than B0. It sums only the 4,096 kept entries.
- R3: the R2 delay node adds 4 frees, so `free_full` can reach 4,100 and the next release can free up to 4 more. RELEASED 15,904 to 15,908, EMPTY LEN the same as RELEASED, COMPACTED 0. The shared count fields still equal B0.
- Debugger: number of NULL slots == EMPTY LEN, about 15,904.

## p-burst (20,000 calls, 80,000 frees)

- R0, R1: as p-control. R1 equals B0 (ALLOC LEN about 80,241).
- R2: one release of 80,000 - 4,096 = 75,904, then one compaction (75,904 >= 65,536, 75,904 > 80,249 / 2, first compaction).
  - RELEASED 75,904, COMPACTED 1, EMPTY LEN 0.
  - ALLOC LEN = B0 ALLOC LEN - 75,904, about 4,345. FREED LEN 4,096.
  - ALLOC MAX 8,192 (pow2 > 4,346). FREED MAX 8,192 (pow2 > 4,097).
  - ALLOC SIZE, ALLOC USED equal B0. FREED SIZE lower than B0.
- R3: COMPACTED 1. RELEASED 75,904 to 75,908, EMPTY LEN = RELEASED - 75,904. FREED LEN about 4,096 to 4,100. ALLOC LEN unchanged from R2 unless the queue runs out.

## p-gate (second burst inside the 10 s gate)

- Hypothesis from implement.md: EMPTY LEN stays high and COMPACTED stays at 1 for the rest of the run.
- Refinement from the source facts above: the gate only blocks while no release happens after the 10 s mark. The first release after that compacts, and a fired `#delay` node can cause that release. Predicted values:
- R0, R1: as p-burst.
- R2 (+1 s): as p-burst R2. RELEASED 75,904, COMPACTED 1, EMPTY LEN 0, ALLOC LEN about 4,345.
- R3 (+1 s, same pass, after burst 2): 80,000 allocations pop the about 4,096 kept entries, then grow the list by about 75,904.
  - ALLOC LEN about 80,249, ALLOC MAX 131,072, FREED LEN about 0, EMPTY LEN 0, COMPACTED 1.
- R4 (+2 s): release of about 75,904 again, but no compaction, because less than 10 s have passed since the first.
  - RELEASED about 151,808 (plus up to 4 from the R2 node), EMPTY LEN about 75,904, COMPACTED 1, ALLOC LEN about 80,249, FREED LEN about 80,000.
- R5 (+5 s): COMPACTED 1. EMPTY LEN and RELEASED up by at most 4 each (R4 node).
- R6 (+15 s): COMPACTED 1 and EMPTY LEN still about 75,904 to 75,912, although more than 10 s have passed. Nothing was freed between about +5.1 s and +15 s, so no release ran the compaction check. This part of the hypothesis is predicted to hold.
- R7 (+17 s): the R6 node is disposed at about +15.1 s, so `free_full` passes 4,096 and the release compacts.
  - COMPACTED 2, EMPTY LEN 0, ALLOC LEN about 4,3xx, ALLOC MAX 8,192, FREED MAX 8,192, FREED LEN about 4,096.
  - If pops by the printing outnumber those 4 frees, `free_full` stays at or below 4,096, no release runs, and R7 shows COMPACTED 1. That outcome would support the hypothesis for this run, and the counters at R6 and R7 will say which happened.
- Prediction for the hypothesis as written: refuted at R7, supported up to R6.

## p-reuse (release without compaction, then reuse of the empty slots)

- R0, R1: as p-release-nocompact.
- R2 (+1 s): RELEASED 15,904, EMPTY LEN 15,904, COMPACTED 0, FREED LEN about 20,000, ALLOC LEN about 20,249.
- R3 (+1 s, same pass, after 2,000 calls = 8,000 pops): the 4,096 kept entries are popped first, then 3,904 NULL slots are refilled.
  - EMPTY LEN about 12,000. FREED LEN about 12,000, all of them NULL, so FREED SIZE about 0.
  - ALLOC LEN unchanged, about 20,249, equal to B0. RELEASED 15,904.
- R4 (+2 s): 8,000 frees plus 4 from the R2 node. Release about 3,904 to 3,908.
  - RELEASED about 19,808 to 19,812. EMPTY LEN about 15,904 to 15,908. FREED LEN about 20,000. COMPACTED 0.
- R5 (+2 s, same pass, after 6,000 calls = 24,000 pops): the whole queue (about 20,000, of which about 15,904 NULL) is used up, then the list grows by about 4,000.
  - EMPTY LEN 0, FREED LEN 0, ALLOC LEN about 24,2xx, equal to B0. RELEASED unchanged from R4.
- R6 (+3 s): 24,000 frees plus 4. Release about 19,908.
  - RELEASED about 39,7xx, EMPTY LEN about 19,908, COMPACTED 0 (19,908 < 65,536). FREED LEN about 24,000.

## Build comparison

- P2 (PR head `f51be57`, base `a4710ab`): EMPTY LEN, RELEASED, COMPACTED and every LEN and MAX field equal P1 for every script. SIZE and USED may differ by a few bytes if the base commits change any string the scripts touch. Any difference is to be explained from `git diff a4710ab f640973` before it is called a divergence.
- L1 (P1 source, gcc, glibc, `malloc_trim` compiled in): the same counts as P1. `malloc_trim` returns memory to the OS and does not touch the pool counters. SIZE and USED may differ by a few bytes because of environment-dependent strings.
