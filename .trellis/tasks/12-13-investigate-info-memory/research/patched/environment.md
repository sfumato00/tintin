# Round 2 environment and run record (PR #320 build)

All round 2 files are under `research/patched/`. Round 1 files were not changed, with one exception: `research/upstream-summary.md` was updated on request. Its round 1 text is kept as `patched/upstream-summary.round1.md`. See "Round 1 files" below.

## Builds

- Every build is a fresh `git archive` export into its own new scratch directory. No build was made in the repository checkout, nothing was installed, and no installed `tt++` was touched.
- Patch: `build/pr320.patch` = `git diff a4710ab f51be57`. It touches `src/data.c`, `src/memory.c`, `src/tintin.h` and `src/update.c`.
  - sha256 `64357152d72d7b25d52f9ccfdb6870c534c9e48e101c1606c373f0ebe8bbdd31`
  - It applies to `f640973` with `git apply` without conflicts. The `src/update.c` hunk lands 7 lines lower.
- B0, round 1 baseline, reused unchanged:
  - Source: `f640973a11e6012dfcb5d27d25cc876618ea7c00`.
  - sha256 `2d1771d59181a51add5539782a8cfdf4244fcb9247f88c6ecad2304dc142b7ce`. Re-checked in this session.
  - For one check, a byte-identical copy was placed at a path of the same length as P1 (`runs/b0-samelen/`).
- P1, primary build:
  - Source: `f640973` with `build/pr320.patch` applied.
  - sha256 `6e5d790c3969411d0d8f26fd1c4a9fa61291008291a0e100e495e339ed1a4ee0` (`build/p1-tt++.sha256`).
  - Reports `TinTin++ 2.02.62b`.
- P2, PR head as is:
  - Source: `f51be57d9d9e3d1a543cad2aaa2ae540901a48f9`, whose base `a4710ab` is behind `f640973`.
  - sha256 `437296b6b31901bf575f12a87c4e00db90d6ea0eff59cba724c41fbdc7c2d024` (`build/p2-tt++.sha256`).
- L1, Linux build:
  - Source: P1 (`f640973` with `build/pr320.patch` applied), built with gcc against glibc.
  - sha256 `690ada8c72f00a28e8dfad508228e8a03e6ac52615c607542bf443d0a28b6057` (`build/l1-tt++.sha256`).
  - `nm` lists `U malloc_trim@GLIBC_2.17` (`build/l1-malloc_trim.txt`), so the `#ifdef __GLIBC__` block is compiled in.
  - The runs did not check whether `malloc_trim` was actually called.

### macOS build commands (B0 in round 1, P1, P2)

```sh
work=$(mktemp -d)/p1            # any fresh, empty directory
mkdir "$work"
git archive f640973a11e6012dfcb5d27d25cc876618ea7c00 | tar -x -C "$work"
(cd "$work" && git apply /path/to/research/patched/build/pr320.patch)     # P1 only; P2 exports f51be57 instead
cd "$work/src"
export CPATH=/opt/homebrew/opt/pcre2/include LIBRARY_PATH=/opt/homebrew/opt/pcre2/lib
./configure && make
```

- Logs:
  - P1: `build/p1-configure.log`, `build/p1-make.log`.
  - P2: `build/p2-configure.log`, `build/p2-make.log`.
- Effective compile line, same as round 1: `gcc -g -O3 -Wall -flto=auto -D_GNU_SOURCE -DHAVE_CONFIG_H`.
- Warnings: P1 has the same set as B0 (16 compiler lines and 1 linker line). The patch adds no warnings.

### Linux build commands (L1)

- Container:
  - Image `debian:bookworm-slim`, digest `sha256:0104b334637a5f19aa9c983a91b54c89887c0984081f2068983107a6f6c21eeb`, linux/arm64.
  - Run with Docker Desktop 29.4.3, using `--rm`.
  - Only the scratch export directory was mounted, at `/work`.
- Script: `build/l1-build.sh`.
  - It installs `gcc make libc6-dev libpcre2-dev zlib1g-dev python3` with apt. This was the only network use.
  - It then runs `./configure && make` in `src/`.
- Toolchain, from `build/l1-env.txt`:
  - Debian 12, gcc 12.2.0, glibc 2.36.
  - libpcre2-8-0 10.42, zlib1g 1.2.13, Python 3.11.2.
  - Kernel `6.12.76-linuxkit` aarch64.
- Compile line: the same as on macOS. gcc printed no warnings (`build/l1-make.log`).
- Features: no gnutls and no zstd, as on macOS (`build/l1-configure.log`).
- Runs used a second container, named `tt-l1-run` and started with the same image and mount. The packages were installed again, all runs went through `docker exec`, and the container was removed with `docker rm -f` afterwards. No container or image created here is left.

## Machine (macOS builds and runs)

- macOS 27.2.1 (26B131), arm64, Apple M2 Max.
- Apple clang 21.0.0 (clang-2100.0.123.102).
- lldb-2100.0.16.12.
- Same machine as round 1.

## Struct offsets

- `build/offsets.c` is the round 1 probe extended with the 7 fields the patch adds. It was compiled against the patched `tintin.h` of P1. Output: `build/offsets.txt`.
- `struct memory_data` is 120 bytes. The first 72 bytes are unchanged. Offsets of the new fields:
  - `free_full` 72, `free_low` 76, `empty` 80.
  - `released` 88, `compacted` 96.
  - `last_trim` 104, `last_compact` 112.
- `struct str_data` (16 bytes) and the offsets used in `struct tintin_data` are unchanged.

## Order of work

- `predictions.md` and the six `p-*.tin` scripts were written, and their hashes recorded in `build/predictions-and-scripts.sha256` (2026-12-13T15:33:33Z), before any `p-*.tin` run on any binary. `predictions.md` was not edited afterwards. Its sha256 is still `10474f60ebe1...`.
- Tool validation came next:
  - P1 `p-control` under lldb (`runs/p1/p-control.lldb1.*`), with no NULL slots.
  - P1 `p-release-nocompact` under lldb (`runs/p1/p-release-nocompact.lldb1.*`), with 15,904 NULL slots, as predicted.
  - A negative test, `selftest_compare.py`, corrupts copies of that run in 6 ways. All 6 were flagged (`runs/tool-validation/selftest-compare.txt`).
- Then all other runs.
- After review of the main results, three cases were added: `p-half-hold.tin`, `p-half-pass.tin` and `p-backtoback.tin`.
  - Their predictions are in `predictions-addendum.md`, a separate file. `predictions.md` was not touched.
  - The addendum and the three scripts were hashed in `build/predictions-addendum.sha256` (2026-12-13T15:53:07Z) before any of them was run.

## Tools (all new, in `patched/`)

- `lldb_pool.py`: port of `../lldb_pool.py`.
  - Reads 120 bytes of `memory_data` and accepts NULL list slots.
  - Walks the pool at the STACK SIZE, ALLOC SIZE, FREED SIZE and EMPTY LEN stops.
  - Records the patched invariants and the wall time of each stop.
  - It is read-only, as in round 1. One breakpoint at the first instruction of `tintin_printf2`. Nothing is evaluated in the process.
- `lldb_run.py`: copy of `../lldb_run.py`. Change: `$POOL_MODULE` selects the lldb module. The default is `lldb_pool`.
- `compare.py`: port of `../compare.py`.
  - Covers 17 fields. RELEASED and COMPACTED are 64-bit.
  - EMPTY LEN is compared with both `empty` and the NULL slots found by the walk.
  - At every walk it checks the invariants listed in `design.md` (round 2), the round 1 checks that still apply, `list_len < list_max`, `free_len <= free_max`, and that RELEASED and COMPACTED never decrease.
- `selftest_compare.py`: negative test for `compare.py`.
- `fields.py`: tabulates the reports in a raw output file and diffs two runs field by field.
- `run_direct.sh`: runs scripts N times from fresh processes through `../run_pty.py` (unchanged, 80x24 pty, 60 s timeout). It saves `.raw`, `.status` and a `.txt` stripped with the round 1 perl filter.
- `lldb_dump.py`, `dump_diff.py` and `dump_classify.py`: diagnostics, used only to trace the SIZE/USED offsets between B0 and P1.
  - `lldb_dump.py` dumps every live list entry (slot, max, len, text) at one stop.
  - `dump_diff.py` diffs two dumps by slot, or with `--multiset` regardless of slot.
  - `dump_classify.py` splits the difference into printed lines, timestamps and other.

## Scripts

- Every script ends with `#end`. Every run has a timeout. All runs are offline.
- Every `#delay` follows `#format {now} {%U}`, which rules out round 1 finding F1 (stale clock). A different effect (F-P5, a long delay body) can still move a report ahead of cleanup. In the main scripts no delay body runs long outside the debugger.
- `p-control.tin`: idle.
- `p-below-keep.tin`: 1,000 calls.
- `p-release-nocompact.tin`: 5,000 calls.
- `p-burst.tin`: 20,000 calls.
- All four of the above use 4 reports: start, same pass after the workload, +1 s, +2 s.
- `p-gate.tin`: 20,000 calls, then a second burst of 20,000 calls at +1 s. Reports at +1 s (twice), +2 s, +5 s, +15 s and +17 s.
- `p-reuse.tin`: 5,000 calls, then 2,000 calls at +1 s and 6,000 calls at +2 s. Each reuse burst is reported in the same pass and again after cleanup.
- The alias is the same as in round 1: `#alias {mkloc} {#local {tmp} {%0}}`.
- Addendum scripts:
  - `p-half-hold.tin`: 20,000 live globals, then 20,000 calls.
  - `p-half-pass.tin`: 15,000 live globals, then 20,000 calls.
  - Both use the p-control schedule. They test `empty > list_len / 2`.
  - `p-backtoback.tin`: clock refreshed, then a `#delay {1}` running 1,000,000 calls, a `#delay {2}` report, and a `#delay {8}` report followed by `#end`.

## Run commands

`P` is `research/patched`, `R` is `research`, `TT` is the binary under test.

```sh
sh "$P/run_direct.sh" "$TT" "$P/runs/p1" 3                  # all six scripts, 3 fresh runs each; same for b0 and p2
python3 "$P/lldb_run.py" 180 "$TT" "$P/p-burst.tin" "$P/runs/p1/p-burst.lldb1" 2> "$P/runs/p1/p-burst.lldb1.status"
python3 "$P/compare.py" "$P/runs/p1/p-burst.lldb1" > "$P/runs/p1/p-burst.lldb1.crosscheck.txt"
python3 "$P/fields.py" diff "$P/runs/b0/p-burst.run1.raw" "$P/runs/p1/p-burst.run1.raw"
```

- L1, inside the container:

```sh
RUN_PTY=/work/tools/run_pty.py sh /work/tools/run_direct.sh /work/tree/src/tt++ /work/runs 3 /work/scripts/p-*.tin
```

- Minimal-environment check on macOS, used to explain the L1 offset:

```sh
/usr/bin/env -i PATH=/usr/bin:/bin HOME=/root HOSTNAME=x /usr/bin/python3 "$R/run_pty.py" 60 "$P/runs/diag-env/p1.p-burst.minenv.raw" "$TT" -G "$P/p-burst.tin"
```

- Entry dump (diagnostic). Index 1 means the second ALLOC SIZE print, i.e. REPORT 1:

```sh
POOL_MODULE=lldb_dump DUMP_AT=1 python3 "$P/lldb_run.py" 120 "$TT" "$P/p-control.tin" "$P/runs/diag/p1.p-control.alloc1"
```

## What was run

- Direct runs, main scripts: 3 runs from fresh processes for each of the 6 main scripts on B0 (`runs/b0/`), P1 (`runs/p1/`), P2 (`runs/p2/`) and L1 (`runs/l1/`). That is 72 runs.
- Direct runs, addendum scripts:
  - `p-half-hold` and `p-half-pass`: 3 runs each on B0, P1, P2 and L1.
  - `p-backtoback`:
    - P1: 15 runs, 5 in `runs/p1/` and 10 in `runs/p1-btb-extra/`.
    - B0: 10 runs, 3 in `runs/b0/` and 7 in `runs/b0-btb-extra/`.
    - L1: 5 runs.
    - Not run on P2.
  - The second L1 container installed only the runtime packages (`python3 libpcre2-8-0 zlib1g`). It ran the same L1 binary (sha256 re-checked inside the container).
- Every direct run exited 0.
- Debugger runs, P1 only: 2 for each main script and for `p-half-hold` and `p-half-pass` (`runs/p1/*.lldb1.*`, `*.lldb2.*`).
  - That is 16 runs with 78 reports, 1,326 displayed values and 312 pool walks.
  - Walks covered up to 160,253 slots and 75,916 NULL slots.
  - `p-backtoback` was not run under the debugger. Walking 4,000,000 entries per stop would distort the timing that case measures.
- Extra direct runs:
  - `runs/b0-samelen/`: B0 copy at a same-length path, 3 scripts.
  - `runs/diag-env/`: P1 with a minimal environment, 8 scripts.
- Diagnostic dumps, B0 and P1, in `runs/diag/`:
  - `p-control` at REPORT 0 and REPORT 1.
  - `p-reuse` at REPORT 3 (after 3,904 NULL slots were refilled).
  - `p-burst` at REPORT 2 (after compaction).
- Back-to-back outcome per run: `runs/compare/p-backtoback.outcomes.txt`.
- Comparisons:
  - `runs/compare/<script>.b0-vs-p1.txt`, `.p1-vs-p2.txt`, `.p1-vs-l1.txt`.
  - `runs/diag-env/l1-vs-p1-minenv.<script>.txt`.
  - Per-build field tables in `runs/tables/`.

## Repeatability

- Every script except `p-backtoback`, on every build (B0, P1, P2, L1): runs 2 and 3 equal run 1 in every displayed field. For the 6 main scripts on B0, P1 and P2, the readable copies are also byte-identical.
- `p-backtoback` has two outcomes by design. See F-P5 in the findings.
- The two lldb runs of each script agree with each other in every field.
- lldb runs equal the direct runs in every field except two cases, both from the back-to-back delay effect (F-P5) caused by stop time:
  - `p-gate` R4 to R7.
  - `p-half-hold` R3.

## Round 1 files

- Before any round 2 work, sha256 of all 192 round 1 files under `research/` (excluding `patched/`) was recorded in the session scratch directory.
- Re-checked before `upstream-summary.md` was edited: no file differed.
- Re-checked at the end: the only file that differs is `research/upstream-summary.md`, which was updated on request. Its round 1 text is in `patched/upstream-summary.round1.md`, which has the same sha256 as the round 1 file (prefix `7d50dced49cf42c4`).

## Notes

- `*.lldb.log` files contain absolute local paths, which is accepted.
- `.snapshots.jsonl` and `.crosscheck.txt` do not contain them. The `prefix:` line of each crosscheck file does contain the local run path. Strip these before sharing outside.
- One command in this session was blocked by a credential guard: counting the shell's environment variables. It was not retried. The environment explanation for the L1 offset therefore rests on the minimal-environment runs, not on a list of variables.
- There is no lint or type-check step for this task. Nothing was committed, pushed or posted.
