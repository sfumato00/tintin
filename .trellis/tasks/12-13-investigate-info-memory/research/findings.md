# Findings: `#info memory` on upstream baseline `f640973`

## Status

- Diagnosis of the maintainer's report: **unresolved**. The report named no field and had no transcript, so nothing below can be matched to it. Every link to that report is **unconfirmed**.
- Reporting defect under the real workload: **not reproduced**. In the idle control and in the 20,000-call burst, every displayed value equals the value recomputed from process memory with a debugger, and the pool's internal state is consistent.
- Two reproducible behaviours were found that can make the output look wrong without the counters being wrong (F1, F3), one latent display defect that needs more than 2 GiB of live strings (F2, synthetic), and one perturbation from capturing (F4).
- Build, machine and exact commands: `environment.md`. All results come from the single unmodified baseline build described there, on arm64 macOS only.

## What was run

- Real workload, direct output, pristine build:
  - `control.tin`: defines the alias, never calls it. Four reports: script start, right after the (empty) workload slot, `#delay 1`, `#delay 2` then `#end`.
  - `burst.tin`: same, plus `#loop {1} {20000} {cnt} {mkloc value $cnt}` where `mkloc` is `#local {tmp} {%0}`.
  - Raw output: `runs/control.run1.raw`, `runs/control.run2.raw`, `runs/control.run3.raw`, `runs/burst.run1.raw`, `runs/burst.run2.raw`, `runs/burst.run3.raw`. The three runs of each script are byte-identical.
  - The PR #320 benchmark script itself was not available offline. The burst was rebuilt from its description (20,000 calls to an alias that creates a local variable).
- Debugger cross-check (lldb, read-only, same binary): `control-dbg.tin`, `burst-dbg.tin` (delays stretched to 6 s / 12 s, nothing else), three runs each: `runs/*-dbg.lldb1..3.*`. Also `control.tin` / `burst.tin` unchanged under lldb, two runs each: `runs/control.lldb1..2.*`, `runs/burst.lldb1..2.*`.
- Scale check, direct only: `burst-200k.tin` (two runs), `burst-1m.tin` (five runs).
- Reduced timing case: `delay-stale.tin`, `delay-fresh.tin`, three runs each.
- Capture path, kept separate: `capture.tin`, three runs.
- Synthetic large-value test, kept separate under `synthetic/`: 40,000 / 48,000 / 56,000 live variables of 40,960 bytes.

## Tested and found consistent

- Displayed value vs argument at the printer vs recomputed value. For all 14 fields of all 4 reports, in 10 debugger runs (560 values): displayed digits == first variadic argument on entry to `tintin_printf2` == value recomputed from memory. `RESULT: 0 of 56 displayed values differ` in every `runs/*.crosscheck.txt`.
  - STACK SIZE == sum of `max` over `stack[0..stack_cap)`.
  - ALLOC SIZE / ALLOC USED == sum of `max` / `len` over list entries not flagged FREE.
  - FREED SIZE == sum of `max` over `list[free[i]]` for `i < free_len`.
  - DEBUG SIZE == `debug_len * 256`.
  - Every MAX / CAP / LEN field == the matching counter in `gtd->memory`.
- Pool state at every walk (120 walks, up to 80,249 entries each): all checks pass.
  - `entry->index == slot` for every list and stack entry. No NULL slots. Flags are only LIST or LIST|FREE.
  - Free index array: every index in bounds, no duplicates, every target flagged FREE, every flagged entry present. Flagged count == distinct free indices == `free_len`.
  - Live count + flagged count == `list_len`.
  - `strlen` == `len` for every live entry (the test behind the `#ERROR: index` line). Zero mismatches.
- No `#ERROR: index ...`, `error: found freed memory not marked as free.`, `memory_stack leak`, `debug_stack leak`, `str_alloc_free` or `str_ptr_realloc` line appeared in any run.
- Burst accounting matches the workload. Derivation: one `#local` node holds 4 pool strings, so 20,000 calls give 80,000 entries.
  - Before cleanup (REPORT 1): ALLOC LEN 80,241, ALLOC SIZE 553,960, FREED LEN 0, and the debugger reads `dispose_list->used == 20000` (one pending node per call).
  - After cleanup (REPORT 2): FREED LEN 80,000 = 4 x 20,000, FREED SIZE 348,894, ALLOC SIZE 205,394 (control: 205,375), ALLOC LEN 80,249. Debugger: 80,000 flagged, 80,000 distinct indices, 249 live.
- Scale: with 200,000 calls FREED LEN is 800,000 after cleanup and the output has the same shape (`runs/burst-200k.run1.txt`, two identical runs). Checked by direct output only.
- Repeatability: every script except `burst-1m.tin` gives byte-identical readable output on every run.

## F1. A `#delay`ed report can run before deferred cleanup (real workload, reproducible)

- Kind: cleanup timing. Not a defect in `#info memory`. The counters are correct for the instant they are read.
- Fields: ALLOC SIZE, ALLOC USED, FREED SIZE, FREED MAX, FREED LEN in a report scheduled with `#delay` after a burst.
- Expected by someone reading the script: a report delayed by 1 s or 2 s runs after `memory_update()` (which runs every 0.1 s), so it shows the freed state. For the 20,000-call burst that is ALLOC SIZE about 205 k, FREED LEN 80,000.
- Actual, `delay-stale.tin` (burst, block 3 s, then `#delay 1` and `#delay 2`):
  - REPORT A: ALLOC SIZE 553,497, ALLOC LEN 80,249, FREED SIZE 0, FREED MAX 1, FREED LEN 0.
  - REPORT B: ALLOC SIZE 554,081, FREED LEN 0.
  - The process exits after 3.05 s, 3.05 s, 3.06 s. The two delays did not wait at all.
- Control, `delay-fresh.tin` (identical except one `#format {now} {%U}` line before the delays):
  - REPORT A: ALLOC SIZE 204,626, FREED SIZE 348,894, FREED MAX 131,072, FREED LEN 80,000.
  - REPORT B: FREED LEN 80,004.
  - The process exits after 5.05 s, 5.06 s, 5.06 s.
- Same effect with nothing artificial, `burst-1m.tin` (`burst.tin` with 1,000,000 calls; the loop takes about 2 s here):
  - REPORT 2 (`#delay 1`) shows ALLOC SIZE 19,094,298 and FREED LEN 0 in 5 of 5 runs.
  - REPORT 3 (`#delay 2`) shows FREED LEN 0 in 2 of 5 runs (run3, run5) and FREED LEN 4,000,004 in 3 of 5 (run1, run2, run4). Identical input, two different outputs, because the loop time sits at the 2 s boundary.
- Same effect under the debugger: with `burst.tin` unchanged, the stops add a few seconds before the main loop starts, and REPORT 2 and 3 then show FREED LEN 0 while the debugger reads `dispose_list->used` = 20,001 and 20,002 (`runs/burst.lldb1.crosscheck.txt`, `runs/burst.lldb2.crosscheck.txt`).
- Repeatability: `delay-stale` and `delay-fresh` are deterministic, 3 of 3 runs each, fresh process each time. `burst-1m` depends on machine speed.
- Earliest supported source location, at the baseline commit:
  - `src/trigger.c:508-510`: `#delay` computes its due time from the cached clock `gtd->utime`.
  - `src/utils.c:286-301`: `gtd->utime` only advances when `utime()` is called.
  - `src/main.c:548`, then `src/main.c:481` and `src/main.c:493`: the clock is set during init, the script file is read, then `mainloop()` starts. Nothing in a plain script load calls `utime()`.
  - `src/update.c:103` and `src/update.c:129-138`: the first pulse refreshes the clock and runs `delay_update()`, so any delay that is already overdue fires at once.
  - `src/update.c:94` and `src/update.c:240-249`: the first `memory_update()` is at pulse 18 (0.18 s), then every 10 pulses.
  - `src/variable.c:1619-1620`: `%U` calls `utime()`, which is why the one-line control behaves differently.
- Observed: the outputs, wall times and pending counts above. Inferred from reading the source, not single-stepped: that the stale clock is the cause. The one-line control supports it.
- Link to the maintainer's symptom: **unconfirmed**. It would fit a benchmark that prints a "before" report, runs a long burst and prints an "after" report through `#delay`, but no transcript shows that this is what happened.

## F2. SIZE and USED fields wrap negative above 2^31 (synthetic only)

- Kind: display formatting. Synthetic test, not a real workload. Scripts and output are under `synthetic/`.
- Fields observed: ALLOC SIZE, ALLOC USED.
- Setup: `synthetic/large-above.tin` keeps 56,000 global variables of 40,960 bytes alive, prints one report and exits.
- Expected ALLOC SIZE: 2,294,666,289. Two independent derivations agree:
  - Arithmetic from runs below the limit: 40,000 variables display 1,639,114,289 and 48,000 display 1,966,890,289, a step of 327,776,000 per 8,000 variables (40,972 each). 1,966,890,289 + 327,776,000 = 2,294,666,289.
  - Debugger: the 64-bit argument on entry to `tintin_printf2` is 2,294,666,289 (`synthetic/runs/large-above.lldb1.crosscheck.txt`, `.lldb2.`).
- Actual ALLOC SIZE displayed: -2,000,301,007, which is 2,294,666,289 - 2^32.
- ALLOC USED: argument 2,294,241,998, displayed -2,000,725,298, again exactly 2^32 lower.
- Below the limit (48,000 variables) displayed value and argument are equal: 1,966,890,289.
- Repeatability: 3 of 3 direct runs and 2 of 2 debugger runs, fresh process each time, identical output.
- Earliest supported source location:
  - `src/data.c:1660`: `quan`, `used`, `max` are `long long`.
  - `src/data.c:1702` and `src/data.c:1703`: they are printed with `%d`.
  - `src/show.c:547-575`: `tintin_printf2` receives the full 64-bit value. `vasprintf` at `src/show.c:560` formats 32 bits of it.
  - The compiler cannot warn: `tintin_printf2` has no format attribute.
- Same pattern, read in the source but not driven past 2^31 here: STACK SIZE (`src/data.c:1673`), FREED SIZE (`src/data.c:1728`), DEBUG SIZE (`src/data.c:1743`). Also `src/data.c:1691` passes a `size_t` to `%d`.
- Reach: needs more than 2,147,483,647 bytes of live or freed pool strings. The 20,000-call burst peaks at 553,960 and the 1,000,000-call burst at 19,094,374, so this workload cannot trigger it.
- Not tested: other ABIs. On arm64 macOS and for values below 2^31 the mismatch is invisible, as the 560 matching values show. Behaviour on 32-bit targets or with a REFORMAT event that changes the format string is unknown.
- Link to the maintainer's symptom: **unconfirmed**, and unlikely for this workload unless the output showed negative numbers.

## F3. Counter meanings that can read as anomalies (real workload, by design)

- Kind: accounting semantics. Every value below is confirmed correct against memory. Listed because each one looks odd next to its neighbours.
- ALLOC LEN is the table length, freed slots included, and never shrinks.
  - After cleanup of the burst: ALLOC LEN 80,249 while the debugger counts 249 live entries. ALLOC SIZE and ALLOC USED on the lines just above it cover only those live entries (205,394 and 4,903).
  - Source: `src/data.c:1685-1706` (the sums skip FREE entries, the LEN line prints `list_len`), `src/memory.c:561-579` (freeing only flags the entry), `src/memory.c:649-679` (`list_len` only grows).
- ALLOC MAX and FREED MAX are array capacities that double: 131,072 for both after 80,000 frees. FREED MAX is 1 while nothing has been freed. Source: `src/memory.c:570-575`, `src/memory.c:666-671`.
- FREED SIZE counts only each entry's `max`. Derived by arithmetic from the displayed counters and `sizeof(struct str_data)` = 16, not measured:
  - 80,000 freed entries show FREED SIZE 348,894 (4.4 bytes each).
  - Each block is allocated as header + `max` (`src/memory.c:672`), so 80,000 x 16 = 1,280,000 bytes of headers are not counted.
  - The slot table and free array hold 131,072 x 8 + 131,072 x 4 = 1,572,864 bytes, not counted either.
  - So the memory kept after this burst is several times what the FREED block suggests.
- One report is not a single snapshot. Printing a line changes the pool.
  - In the idle control, within REPORT 0, the debugger's live `max` sum is 204,274 at the STACK SIZE print, 204,430 at the ALLOC SIZE print and 204,590 at the FREED SIZE print, with ALLOC LEN fixed at 237 (`runs/control-dbg.lldb1.crosscheck.txt`).
  - Two reports with nothing between them therefore differ: control REPORT 0 and 1 show ALLOC SIZE 204,430 and 205,054.
- STACK LEN is the call depth at the moment of the call: 5 from a script file, 2 from a `#delay`.
- Link to the maintainer's symptom: **unconfirmed**. A large ALLOC LEN next to a small ALLOC SIZE after cleanup is the most visible of these.

## F4. Capturing the report changes what it reports (separate check)

- Kind: perturbation by the capture path. Direct output only, no debugger run.
- `capture.tin`, after cleanup of the same burst, three identical runs (`runs/capture.run1.txt`):
  - Direct report: FREED LEN 80,000, ALLOC SIZE 204,659.
  - Report run through `#line capture {cap} {#info memory}`: FREED LEN 79,948, ALLOC SIZE 205,402. Storing the captured lines takes 52 entries off the free list while the report is being produced.
  - Next direct report: FREED LEN 79,924.
  - The 14 lines printed back from the variable are identical to the 14 lines displayed during the capture.
  - The captured report is also still displayed on screen.
- Not tested: a `REFORMAT` event (`src/show.c:554-557`), which replaces the format string before the same arguments are formatted.

## Status of the leads in `baseline.md`

- `long long` printed through `%d`: real, confirmed only synthetically above 2^31 (F2). No effect on the real workload.
- ALLOC LEN prints the whole list length: confirmed, by design (F3).
- Cleanup timing: confirmed to matter, and in a way the lead did not predict. A delayed report is not guaranteed to follow cleanup (F1).
- Inconsistent pool state: not found. All integrity checks pass.

## Limits

- One platform and one build: arm64 macOS, Apple clang, `-O3 -flto=auto`, no gnutls, no zstd. No Linux, gcc or 32-bit run.
- Baseline only. The PR #320 branch was not run. If the maintainer's output came from the patched build, its extra lines (EMPTY LEN, RELEASED, COMPACTED) and its NULL slots are outside what was tested here.
- Offline only: no MUD session, no triggers on incoming text, no user input.
- Debugger cross-checks cover the idle control and the 20,000-call burst. The 200,000 and 1,000,000-call runs and the capture run were checked by direct output only.
- Not tested: `#info memory` called from inside the alias, a REFORMAT event, `#info memory` in multiple sessions.
- Raw debugger artifacts (`*.lldb.log`, `*.crosscheck.txt`) and `runs/pristine-tt++.sha256` are kept unedited and contain local absolute paths of the build and task directories. Strip those paths before sharing these files outside; `findings.md`, `environment.md` and `upstream-summary.md` contain none.
- Independent re-check by the main session (fresh process, same binary, sha256 prefix `2d1771d59181` re-verified): `delay-stale.tin` again printed ALLOC SIZE 553,497 / 554,081 and FREED LEN 0 / 0, exiting after 3.06 s; `delay-fresh.tin` again printed ALLOC SIZE 204,626 / 205,127 and FREED LEN 80,000 / 80,004, exiting after 5.06 s.

## Evidence still needed from upstream

- The exact output that looked unusual, copied as text, and which line or number was unexpected.
- The script or commands used, and how the report was invoked: typed, from a script file, from `#delay` or a ticker, captured, or inside an event.
- When it was invoked relative to the burst, and how long the burst took.
- Commit, and whether the PR #320 patch was applied.
- OS, architecture (32 or 64 bit), compiler.
- Whether any number was negative, and whether a `#ERROR: index` or `error: found freed memory` line appeared.
