# Findings: `#info memory` on the PR #320 build

## Status

- Wrong or inconsistent displayed value, or violation of the patch's pool invariants: **none observed**. This covers P1 (`f640973` + PR #320 diff), P2 (PR head `f51be57`) and L1 (P1 source, gcc/glibc, `malloc_trim` compiled in).
- Diagnosis of the maintainer's report: **unresolved**. There is no transcript, so every link below to the maintainer's symptom is **unconfirmed**.
- Found: seven behaviours that can make the output look odd while the counters are correct (F-P1 to F-P7). F-P5 also affects the unpatched baseline.
- Builds, hashes and commands are in `environment.md`. Predictions were written before the runs: `predictions.md` covers the main cases and `predictions-addendum.md` the three added cases.

## What was run

- Builds:
  - B0: round 1 baseline, sha256 `2d1771d5...`.
  - P1: sha256 `6e5d790c...`.
  - P2: sha256 `437296b6...`.
  - L1: sha256 `690ada8c...`.
- Main scripts:
  - `p-control`: idle.
  - `p-below-keep`: 1,000 calls.
  - `p-release-nocompact`: 5,000 calls.
  - `p-burst`: 20,000 calls.
  - `p-gate`: a second 20,000-call burst inside the 10 s gate, then reports at +15 s and +17 s.
  - `p-reuse`: release, then 2,000 and 6,000 calls that reuse the empty slots.
- Added scripts:
  - `p-half-hold`: 20,000 live globals + 20,000 calls.
  - `p-half-pass`: 15,000 live globals + 20,000 calls.
  - `p-backtoback`: a delay body with 1,000,000 calls, then a delayed report.
- Every `#delay` follows `#format {now} {%U}`, which excludes round 1 F1.
- Direct output:
  - 3 fresh runs per script on B0, P1, P2 and L1.
  - `p-backtoback`: 15 runs on P1, 10 on B0, 5 on L1. Not run on P2.
- Debugger: P1 only, 2 runs per script except `p-backtoback`. That is 16 runs, 78 reports and 1,326 values.
- Diagnostics:
  - Dumps of every live entry on B0 and P1 at the same stop.
  - P1 re-run with a minimal environment.
  - B0 copy run from a path of the same length.

## Tested and found consistent

- **Displayed vs printer argument vs recomputed from memory:**
  - 1,326 values (17 fields x 78 reports). 0 differ.
  - RELEASED and COMPACTED are read as 64-bit.
  - EMPTY LEN is compared both with `empty` and with the NULL slots counted by a walk at the same stop.
- **Pool walks:** 312 walks, up to 160,253 slots and 75,916 NULL slots. All pass. Checks:
  - `empty` == NULL slots.
  - `free_full` == non-NULL targets in `free[]` == entries flagged FREE.
  - Every NULL slot appears in `free[]` exactly once.
  - `free[0..free_low)` contains only NULL targets; `free[free_low..free_len)` contains only non-NULL ones.
  - `entry->index == slot` for every non-NULL entry, including after compaction.
  - `free_len == free_full + NULL targets`.
  - live + flagged + NULL == `list_len`.
  - `strlen == len` for live entries.
  - `list_len < list_max` and `free_len <= free_max`.
  - RELEASED and COMPACTED never decrease.
- **Checker validation:** `selftest_compare.py` corrupts a real run in 6 ways. All 6 are flagged.
- **Error lines:** none in any run on any build.
- **Thresholds: each condition decided at least one case, and each was decided as the code reads:**
  - KEEP 4096:
    - `p-below-keep`: at most 4,004 entries held, nothing released.
    - `p-release-nocompact`: 15,904 released (= 20,000 − 4,096).
  - COMPACT_MIN 65536: `p-release-nocompact` (EMPTY 15,908) and `p-reuse` (EMPTY 19,908) did not compact.
  - `empty > list_len/2`:
    - `p-half-hold`: 75,904 is not more than 160,253 / 2, so no compaction.
    - `p-half-pass`: 75,904 is more than 140,253 / 2, so it compacted.
  - 10 s gate: `p-gate` (F-P2).
- **Code paths exercised:**
  - Release.
  - Compaction, with renumbering checked.
  - NULL-slot refill: `p-reuse` R3 refilled 3,904 slots; R5 refilled all of them, then the list grew by 3,996.
- **Against B0 running the same scripts:**
  - STACK and DEBUG fields are equal in every report.
  - ALLOC LEN/MAX and FREED LEN/MAX are equal until the first compaction.
  - FREED SIZE is equal while RELEASED is 0, and lower after a release.
  - ALLOC SIZE/USED are not equal (F-P6).
- **Repeatability:**
  - Every script except `p-backtoback` repeats exactly on every build.
  - The two lldb runs of each script agree with each other.
  - lldb runs equal the direct runs except where F-P5 occurred under the debugger.

## Predictions vs actual (P1)

- `p-control`: the new fields are 0, as predicted. "Equal to B0" was not met for ALLOC SIZE/USED from R1 on (F-P6).
- `p-below-keep`: no release, as predicted. FREED LEN 4,000 then 4,004.
- `p-release-nocompact`: RELEASED/EMPTY 15,904 then 15,908, COMPACTED 0, as predicted.
- `p-burst`: RELEASED 75,904, COMPACTED 1, EMPTY 0, ALLOC LEN 4,349 (= 80,253 − 75,904), FREED LEN 4,096, ALLOC MAX and FREED MAX 8,192. R3: RELEASED 75,908, EMPTY 4. As predicted.
- `p-gate`: as predicted. The implement.md hypothesis held through R6 and was refuted at R7 (F-P2).
- `p-reuse`: R3 12,000 / 12,000 / FREED SIZE 0; R4 RELEASED 19,812; R5 EMPTY 0, FREED LEN 0, ALLOC LEN 24,253; R6 RELEASED 39,720, EMPTY 19,908. As predicted.
- `p-half-hold` and `p-half-pass`: as predicted.
- `p-backtoback`: predicted about 9 in 10 runs before cleanup. Actual: P1 12 of 15, B0 9 of 10, L1 5 of 5.
- P2: identical to P1, as predicted.
- L1: patch counters identical to P1, as predicted, but with a constant startup offset (F-P7).

## F-P1. Released slots stay in FREED LEN and ALLOC LEN until compaction

- **Kind:** accounting semantics of the patch. Real workload. The values were confirmed against memory.
- **Fields:** FREED LEN and ALLOC LEN, read together with FREED SIZE and EMPTY LEN.
- **Expected:**
  - Under the baseline meaning, FREED LEN counts held freed strings, and FREED SIZE is above 0 whenever FREED LEN is.
  - Under the patch, FREED LEN = `free_len` = `free_full` + NULL slots in the queue, and ALLOC LEN = `list_len` = live + flagged + NULL.
- **Actual:**
  - `p-reuse` R3: FREED LEN 12,000, FREED SIZE 0, EMPTY LEN 12,000. Debugger: 12,000 NULL targets, `free_full` 0.
  - `p-gate` R6: FREED LEN 80,012, FREED SIZE 16,734, EMPTY LEN 75,916, so 4,096 strings are held.
  - `p-release-nocompact` R2: ALLOC LEN 20,253 = 253 live + 4,096 flagged + 15,904 NULL (debugger).
- **Repeatability:** 3 of 3 direct runs on every build; 2 of 2 lldb runs.
- **Source (P1 tree):**
  - `memory.c:798`: release sets `list[index] = NULL` and leaves the index in `free[]`.
  - `data.c:1711`: prints `list_len`.
  - `data.c:1741`: prints `free_len`.
  - `data.c:1722-1725`: FREED SIZE skips NULL targets.
  - `tintin.h:1587-1589`: the field comments.
- **Linux:** holds (L1 matches P1 in the same environment).
- **Link to the maintainer's symptom:** unconfirmed.

## F-P2. Compaction waits for the next release after the 10 s gate

- **Kind:** behaviour of the patch. The counters are correct.
- **Fields:** EMPTY LEN, COMPACTED, ALLOC LEN, ALLOC MAX, FREED LEN, FREED MAX.
- **Expected:**
  - implement.md hypothesis: EMPTY stays high and COMPACTED stays at 1.
  - From the source: compaction is checked only inside a release that freed at least one entry (`memory.c:806-819`). `str_pool_compact` has a single caller, at `memory.c:819`. So compaction should come with the first release after the gate.
- **Actual, `p-gate`:**
  - R4 (+2 s): RELEASED 151,812, EMPTY 75,908, COMPACTED 1, ALLOC LEN 80,265, ALLOC MAX 131,072.
  - R5 (+5 s): EMPTY 75,912.
  - R6 (+15 s): EMPTY 75,916, COMPACTED 1.
  - R7 (+17 s): COMPACTED 2, EMPTY 0, ALLOC LEN 4,345, ALLOC MAX and FREED MAX 8,192, FREED LEN 4,096.
  - Debugger: `last_compact` stays the same until R7, then moves 15 s forward.
  - What triggered it: R6's delay node was disposed (4 frees), `free_full` reached 4,100, the release freed at least one entry, and the gate was open.
- **Repeatability:** 3 of 3 direct runs on P1, P2 and L1; 2 of 2 lldb runs.
- **Inferred, not run:** a session that frees nothing after the gate keeps the full-size arrays and a high EMPTY LEN. Observed only for about 5 s past the gate.
- **Linux:** holds.
- **Link to the maintainer's symptom:** unconfirmed.

## F-P3. RELEASED and EMPTY LEN creep upward after the first release

- **Fields:** RELEASED, EMPTY LEN.
- **Expected:** after a release, `free_full` sits at exactly 4,096. Any later free pushes it above that, and the next `memory_update()` releases the excess (`memory.c:781-811`).
- **Actual:** +4 for each fired `#delay` (4 frees per node).
  - `p-release-nocompact`: 15,904 then 15,908.
  - `p-burst`: RELEASED 75,904 then 75,908, and EMPTY 0 then 4 right after the compaction.
  - `p-gate` R4 to R7: +4 per report.
  - `p-half-pass`: R2 to R3.
  - The debugger shows `free_full` = 4,096 at every stop after a release.
- **Repeatability:** every run.
- **Linux:** holds.
- **Link to the maintainer's symptom:** unconfirmed.

## F-P4. ALLOC MAX and FREED MAX shrink on compaction and move independently

- **Fields:** ALLOC MAX, FREED MAX.
- **Expected:**
  - Baseline: both only ever grow, by doubling.
  - Patch: compaction resets them to the smallest power of two above the length (+1), with a minimum of 2048 (`memory.c:727-736`, `memory.c:766-770`).
- **Actual:**
  - `p-burst` R1 to R2: ALLOC MAX 131,072 to 8,192; FREED MAX 1 to 8,192.
  - `p-gate` R3: ALLOC MAX 131,072 while FREED MAX is 8,192. R4: FREED MAX 131,072. R7: both 8,192.
  - `p-half-pass` R2: ALLOC MAX 65,536.
- **Repeatability:** every run.
- **Linux:** holds.
- **Link to the maintainer's symptom:** unconfirmed.

## F-P5. A delayed report can run before cleanup even with a fresh clock (both builds)

- **Kind:** report timing. Not a defect in `#info memory`: the counters are correct for the moment they are read (0 mismatches in the lldb runs where it happened).
- **Fields:** every pool field in a delayed report that follows a long delay body.
- **Expected by a script author:** a `#delay {2}` report runs after the cleanup of the `#delay {1}` body's work.
- **Source (P1 tree; same in the baseline):**
  - `update.c:41-53`: delays are updated every pulse; memory every 10th pulse.
  - `update.c:103`: the clock is read at the start of each pulse.
  - `update.c:135` (`delay_update`) runs before `update.c:246` (`memory_update`) within a pulse.
  - `update.c:983`: a delay fires only if it was due by that start-of-pulse clock.
  - Inferred consequence: a delay that comes due during a long body fires on the next pulse, before cleanup, unless the body's own pulse was a memory pulse. That is about 9 in 10 runs. Not single-stepped.
- **Actual, `p-backtoback` R2:**
  - Ran before cleanup in P1 12 of 15 runs, B0 9 of 10, L1 5 of 5. The report then shows FREED LEN 0 and ALLOC LEN 4,000,257; on P1 also EMPTY 0, RELEASED 0, COMPACTED 0.
  - In the other runs it shows the cleaned-up state: P1 RELEASED 3,995,908, COMPACTED 1, ALLOC LEN 4,349.
  - R3 (+8 s) shows the cleaned-up state in every run.
  - Under lldb, stop time alone produced the same effect: `p-gate` R4 (pending 20,002) and `p-half-hold` R3 (pending 2), each 2 of 2 runs.
- **Repeatability:** the rates above, each from a fresh process.
- **Relation to round 1 F1:** a different cause. `#format {now} {%U}` was in place.
- **Workaround, checked by the main session:** `runs/verify-main/chained.tin` schedules the report from the end of the burst body (`#format {now} {%U};#delay {1} {#info memory}` after the 1,000,000 calls). It showed the cleaned-up state in 3 of 3 fresh runs on P1 (FREED LEN 4,096, RELEASED 3,995,908, COMPACTED 1) and 3 of 3 on B0 (FREED LEN 4,000,004). The main session also re-counted the stored `p-backtoback` R2 outputs and confirmed the rates above (P1 12 of 15, B0 9 of 10, L1 5 of 5), and re-ran `p-burst` and `p-gate` on P1 with identical results.
- **Linux:** holds (5 of 5).
- **Link to the maintainer's symptom:** unconfirmed. It would fit a benchmark that runs the burst inside one `#delay` and reports from a later one.

## F-P6. ALLOC SIZE and ALLOC USED differ from the baseline because report lines are pool strings

- **Kind:** measurement effect of the 3 extra report lines (`data.c:1743-1745`). Not the release logic.
- **Fields:** ALLOC SIZE, ALLOC USED.
- **Expected:** prediction G2 said both equal B0 in every report.
- **Actual:**
  - Equal at R0 in every script.
  - From R1 on, SIZE differs by −11 to +25 and USED by −14 to −3.
- **Trace:** I dumped every live entry on B0 and P1 at the same stop, at three points. At each point the whole difference is in printed-line strings (`#INFO MEMORY: ...`, `=== REPORT ...`, empty lines). The only other entries that differ are timestamps (`$now`, delay due times) of the same size. Nothing else differs.
  - Idle, `p-control` R1: −5 / −11.
  - After 3,904 NULL slots were refilled, `p-reuse` R3: +5 / −3.
  - After compaction, `p-burst` R2: +21 / −11.
- **Ruled out:** the binary's path. A byte-identical B0 copy at a path of the same length gives the same offsets.
- **Repeatability:** every run.
- **Linux:** not tested; there is no Linux baseline.
- **Link to the maintainer's symptom:** unconfirmed. It matters to anyone diffing master output against patched output.

## F-P7. L1 differs from P1 only by an environment-dependent startup offset

- **Kind:** build comparison. Not a patch effect.
- **Fields:** ALLOC LEN −28, ALLOC SIZE −91, ALLOC USED −63, constant from R0 in every script.
- **Check:** P1 re-run on macOS with `env -i PATH=... HOME=... HOSTNAME=...` printed the same values as L1 in every field of all 8 non-timing scripts. Inferred: some startup strings depend on the process environment.
- **Linux:** this finding is the Linux comparison itself.

## Round 1 findings on the patched build

- F1 (stale clock): not re-tested. All scripts refresh the clock first. The patch does not touch `trigger.c` or `utils.c`, so it is expected to persist (inferred).
- F2 (`%d` for `long long`): still present at `data.c:1673, 1707, 1708, 1738, 1757`. RELEASED and COMPACTED use `%lld`. EMPTY LEN is an `int` printed with `%d`, which is correct. The >2 GiB test was not re-run.
- F3: "ALLOC LEN never shrinks" no longer holds on the patched build, because compaction shrinks it. FREED SIZE still sums `max` only. The LEN fields now include NULL slots (F-P1).
- F4 (capture): not re-tested.

## Limits

- Platforms:
  - P1 and P2: arm64 macOS, clang.
  - L1: arm64 Linux in a Docker linuxkit VM, gcc 12, glibc 2.36.
  - No x86_64 and no 32-bit build.
- Debugger: P1 on macOS only. P2 and L1 were checked from direct output only. Whether `malloc_trim` was actually called at runtime was not checked.
- `p-backtoback` was not run under the debugger or on P2.
- Offline only: no MUD session, triggers or input. REFORMAT, capture and multiple sessions were not tested on the patched build.
- Other unrelated test processes were running on the same machine. Outputs are deterministic except `p-backtoback`, whose rate may depend on load.
- Raw `*.lldb.log` files and the `prefix:` line of each crosscheck file contain local paths. Strip them before sharing.

## Evidence still needed from upstream

- The exact output that looked unusual, copied as text, and which line or number was unexpected.
- Whether it came from the PR #320 build: are the EMPTY LEN, RELEASED and COMPACTED lines present?
- How the report was invoked: typed, from a script, from a `#delay` or ticker, captured. Whether the burst itself ran inside a `#delay`, and how long it took.
- Commit, OS, architecture, compiler.
- Whether any number was negative, and whether an `#ERROR: index` or `error: found freed memory` line appeared.
