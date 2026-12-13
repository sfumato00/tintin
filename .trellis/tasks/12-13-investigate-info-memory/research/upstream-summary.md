# `#info memory` on master (f640973) and on the PR #320 build: what I could and could not reproduce

Not posted anywhere. Draft for upstream review.

I couldn't tell which part of the `#info memory` output looked unusual, so I checked all of it on two builds.

- Unpatched master `f640973`.
- `f640973` with the PR #320 diff applied (`git diff a4710ab f51be57`).
- I also ran the PR head `f51be57` as is. It printed exactly the same values as the patched build.
- I also built the patched source with gcc/glibc on Debian 12 aarch64, which compiles `malloc_trim` in. With the same environment variables it printed exactly the same values as the macOS build. With its default container environment it starts with 28 fewer pool strings, and every later report keeps that offset.

Workloads: an idle control and N calls to an alias that creates a local variable, with N of 1,000, 5,000 or 20,000. I also ran:

- A second burst inside the 10 s compaction window.
- Bursts that reuse released slots.
- Bursts on top of 15,000 or 20,000 live globals, which test `empty > list_len / 2`.

Main platform: arm64 macOS, clang.

## Is any number wrong?

- No. I did not reproduce a wrong or inconsistent value on either build.
- On master (first round) I compared every printed value with the pool itself in lldb. lldb was read-only and stopped at each `tintin_printf2` call. All 14 fields matched.
- On the patched build I did the same for all 17 fields. I also checked the patch's own invariants at every report:
  - `empty` equals the number of NULL slots.
  - `free_full` equals the number of entries flagged FREE.
  - Every NULL slot is in `free[]` exactly once.
  - `free[0..free_low)` holds only NULL slots.
  - `index == slot` after compaction.
  - FREED LEN = held + empty.
- The patched-build check covered 1,326 values and 312 full pool walks, with up to 160,253 slots and 75,916 NULL slots. All pass.
- No `#ERROR: index` or `error: found freed memory` line appears.
- Results repeat exactly from a fresh process, except the timing case described below.

## On the PR #320 build, what can look odd while the numbers are correct

- **FREED LEN and ALLOC LEN count released slots until the next compaction.** FREED SIZE counts only held strings, so the three fields can look inconsistent. Two examples:
  - After 5,000 calls and then 2,000 reuse calls, the report shows `FREED LEN: 12000`, `FREED SIZE: 0` and `EMPTY LEN: 12000`. Every queue entry is an empty slot.
  - After 5,000 calls, `ALLOC LEN` is 20,253. That is 253 live strings, 4,096 held and 15,904 NULL.
- **The 10 s gate postpones compaction until the next release.**
  - A second burst within 10 s is released but not compacted (EMPTY LEN 75,908, ALLOC LEN 80,265, COMPACTED 1).
  - The test then went quiet. At +15 s, well past the gate, it still had not compacted (EMPTY LEN 75,916, COMPACTED 1).
  - The next free, a fired `#delay` node (4 strings), pushed the held count over 4,096. That release ran the check and compacted: `COMPACTED: 2`, `EMPTY LEN: 0`, `ALLOC LEN: 4345`.
  - `str_pool_compact()` is only called from inside a release (`memory.c:819` in the patched tree). So I expect a session that frees nothing to keep the large `list` and `free` arrays and a high EMPTY LEN. That last point comes from reading the code. My runs saw it only for about 5 s past the gate.
- **The other two conditions behave as written.**
  - With 20,000 live globals, 75,904 empty slots are not more than half of 160,253, so nothing is compacted (COMPACTED 0).
  - With 15,000 globals the same release does compact, and ALLOC LEN drops by 75,904 to 64,349.
- **RELEASED keeps creeping up after the first release.** The held entries stay at 4,096, so each later free releases one older entry at the next `memory_update()`. In my scripts each fired `#delay` adds 4 to RELEASED, and right after a compaction EMPTY LEN goes from 0 to 4.
- **ALLOC MAX and FREED MAX now shrink, and they move independently.**
  - After compaction they drop from 131,072 to 8,192.
  - During the second burst ALLOC MAX is 131,072 while FREED MAX is 8,192.
- **ALLOC SIZE and ALLOC USED differ from master by a few bytes even when idle**, by -11 to +25 and -14 to -3.
  - The report's printed lines are themselves pool strings, and the patched report prints 3 more of them.
  - I dumped the pool at the same point on both builds at three points: idle, right after 3,904 released slots were refilled, and right after a compaction.
  - At all three points the whole SIZE/USED difference comes from printed-line strings. The only other entries that differ are timestamps, whose sizes are the same.
  - Anyone comparing master and patched output should expect this.

## Timing: a delayed report can run before cleanup (both builds)

- **Stale clock (first round).** `#delay` measures from `gtd->utime`, which goes stale while a script loads or a long command runs. Adding `#format {now} {%U}` before the `#delay` avoids this case. I did that in every patched test.
- **A long delay body (new).** `delay_update()` runs every pulse and fires delays that were due when the pulse started. `memory_update()` runs every 10th pulse. So a `#delay` that comes due while an earlier delay's body is still running fires on the next pulse, usually before cleanup, even with a fresh clock.
  - Test: `#delay {1}` runs 1,000,000 calls (about 2 s), then `#delay {2}` prints a report.
  - The report showed the pool before cleanup, for example `FREED LEN: 0` and `ALLOC LEN: 4000257`. That happened in:
    - 12 of 15 runs on the patched build.
    - 9 of 10 on master.
    - 5 of 5 on the Linux build.
  - In the other runs it showed the cleaned-up state.
  - The same thing happened under lldb whenever a report's debugger stops ran past the next delay.
  - It would affect a benchmark that runs the burst inside a `#delay` and reports from a later one.

## Also still true on master

- The SIZE fields (STACK, ALLOC, FREED, DEBUG) and ALLOC USED are `long long` but printed with `%d`. Above 2 GiB they print negative. In a synthetic test on master, `ALLOC SIZE` printed `-2000301007` while the argument was 2,294,666,289.
- The patch keeps those `%d` lines. Its new RELEASED and COMPACTED lines use `%lld`.
- I did not repeat the >2 GiB test on the patched build.

## What I can't say

I can't say that any of these is what you saw. If you can paste the output and say how `#info memory` was called (typed, from a script, from a `#delay`, captured), on which commit or patch, and on which platform, I can check that exact case. Scripts and raw output for everything above are available.
