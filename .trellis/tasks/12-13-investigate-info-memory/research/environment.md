# Environment and run record

All results in this task come from one binary: an unmodified build of the baseline commit. No second (instrumented or debug) build was made. Nothing was installed and the repository checkout was not built or changed.

## Baseline

- Commit: `f640973a11e6012dfcb5d27d25cc876618ea7c00` (tip of `upstream/master`, without the PR #320 pool-release patch).
- Reported version: `TinTin++ 2.02.62b` (`tt++ -V`).
- Source obtained with `git archive` into a fresh directory, never from the working tree (the checked-out branch `fix/release-pooled-strings` does not contain this commit).
- Source integrity: after the build, `diff -rq` between a second fresh `git archive` export and the build directory lists only generated files (`src/Makefile`, `src/config.h`, `src/config.log`, `src/config.status`, `src/tt++`, object files). No source file differs.
- Binary: `$work/src/tt++`, where `$work` is the fresh export directory created by the build commands below (a local temporary directory).
  - sha256 `2d1771d59181a51add5539782a8cfdf4244fcb9247f88c6ecad2304dc142b7ce` (recorded before the first run in `runs/pristine-tt++.sha256`, re-checked unchanged after the last run).
  - The scratchpad is not durable. Rebuild with the commands below if it is gone.

## Machine and toolchain

- OS: macOS 27.2.1 (build 26B131), Darwin 27.2.0, arm64, Apple M2 Max, 64 GB RAM, 16 KiB pages.
- Compiler: Apple clang 21.0.0 (clang-2100.0.123.102), target arm64-apple-darwin27.2.0, invoked by the Makefile as `gcc`. Command Line Tools 26.4.1. GNU Make 3.81.
- Effective compile line (from `build/make.log`): `gcc -g -O3 -Wall -flto=auto -D_GNU_SOURCE -DHAVE_CONFIG_H -c <file>.c`
- Link line: `... -o tt++ <objects> -lm -lpcre2-8 -lutil -lpthread -lz`
- Debugger: lldb-2100.0.16.12 (embedded Python 3.9.6). It could launch and stop the binary without prompts.
- Wrapper scripts ran under Python 3.14.6.

## Libraries detected by configure (`build/configure.log`)

- pcre2: found, Homebrew 10.49, `/opt/homebrew/opt/pcre2` (required).
- zlib: found, system `/usr/lib/libz.1.dylib` 1.2.12.
- libutil, libpthread, libm: found.
- gnutls: header not found, so no TLS support in this build.
- zstd: header not found, so no MCCP4 support in this build.
- Runtime linkage (`otool -L`): libSystem, libpcre2-8.0, libutil, libz.

## Build attempts, in order

Three attempts were needed. The first two failed and none of their output was used for any run.

- Attempt 1, the plan's plain command, failed at configure.
  - Command: `./configure && make`
  - Failure: `configure: error: pcre2 header file not found, is the development part present`
  - Cause: pcre2 is installed under `/opt/homebrew`, which this compiler does not search by default.
  - Log: `build/configure-attempt1-plain-failed.log`
- Attempt 2 passed configure and failed at make.
  - Command: `./configure CPPFLAGS="-I/opt/homebrew/opt/pcre2/include" LDFLAGS="-L/opt/homebrew/opt/pcre2/lib" && make`
  - Failure: `./tintin.h:24:10: fatal error: 'pcre2.h' file not found`
  - Cause: `Makefile.in` uses `$(INCS) $(CFLAGS)` and ignores `CPPFLAGS`.
  - Log: `build/make-attempt2-cppflags-failed.log`
  - This directory was set aside as `pristine-failed-attempts` and never run.
- Attempt 3 succeeded, in a new export, with the plan's command unchanged and two environment variables added.

```sh
base=f640973a11e6012dfcb5d27d25cc876618ea7c00
work=$(mktemp -d)/pristine   # any fresh, empty directory
mkdir "$work"
git archive "$base" | tar -x -C "$work"
cd "$work/src"
export CPATH=/opt/homebrew/opt/pcre2/include LIBRARY_PATH=/opt/homebrew/opt/pcre2/lib
./configure && make
```

- What the change means for "unmodified baseline":
  - No source file, configure option or compiler flag was changed. `CPATH` and `LIBRARY_PATH` only tell clang where the pcre2 header and library are.
  - The build still differs from a Linux build in ways that could matter to the maintainer's case: clang instead of gcc, arm64, LTO at `-O3`, no gnutls, no zstd.
- Build output: 17 warning lines (16 from the compiler, 1 from the linker), none about `#info memory` formats (`tintin_printf2` has no format attribute, so `-Wall` cannot check them). One relevant warning: `data.c:1660:28: warning: variable 'max' set but not used`. The linker warning is about the pcre2 dylib being built for a newer macOS. Full text in `build/make.log`.

## Why a wrapper is needed to run offline

- `tt++` exits at startup when stdin/stdout are not a terminal (`reset_terminal: tcsetattr ... Operation not supported by device`).
- `run_pty.py` gives it a fresh 80x24 pseudo-terminal with `TERM=xterm`, types nothing, saves every byte it writes, and kills it after a timeout. Nothing connects to a MUD.
- In an ordinary terminal the equivalent is simply `tt++ -G <script>.tin`.

## Exact run commands

`TT` is the binary above, `R` is this `research/` directory.

- Direct runs (real workload and control):

```sh
python3 "$R/run_pty.py" 60 "$R/runs/control.run1.raw" "$TT" -G "$R/control.tin" 2> "$R/runs/control.run1.status"
python3 "$R/run_pty.py" 60 "$R/runs/burst.run1.raw"   "$TT" -G "$R/burst.tin"   2> "$R/runs/burst.run1.status"
```

- The same form was used for `delay-stale`, `delay-fresh`, `burst-200k`, `burst-1m`, `capture` (timeout 120) and for `synthetic/large-below-40000`, `synthetic/large-below`, `synthetic/large-above` (timeout 150, output under `synthetic/runs/`).
- Debugger cross-check runs:

```sh
python3 "$R/lldb_run.py" 300 "$TT" "$R/burst-dbg.tin" "$R/runs/burst-dbg.lldb1" 2> "$R/runs/burst-dbg.lldb1.status"
python3 "$R/compare.py" "$R/runs/burst-dbg.lldb1" > "$R/runs/burst-dbg.lldb1.crosscheck.txt"
```

- Synthetic runs under the debugger skip the per-entry walk: prefix the `lldb_run.py` command with `POOL_WALK=0`.
- Readable copies of raw output (`*.txt` next to each `*.raw`) are derived, not raw. They were produced with:

```sh
perl -pe 's/\e\][^\a]*\a//g; s/\e\[[0-9;?>#]*[A-Za-z]//g; s/\e[=>]//g; s/\r//g' file.raw > file.txt
```

## How the debugger cross-check works

- One breakpoint on the first instruction of `tintin_printf2` (`breakpoint set -n tintin_printf2 -K false`). The callback in `lldb_pool.py` only reads registers and memory, then lets the process continue. No expression is evaluated in the process and no code is added to the allocator.
- At each `#INFO MEMORY` print it records the format string (`x1`), the first variadic argument (8 bytes at `[sp]`, which is where Apple arm64 passes variadic arguments) and the counters in `gtd->memory`.
- At the `STACK SIZE`, `ALLOC SIZE` and `FREED SIZE` prints it also walks the whole pool: every stack entry, every list entry header, the string bytes of every live entry, and the free index array.
- The binary has no usable DWARF (it is linked with `-flto=auto` and its debug map points at a temporary `/tmp/lto.o`). Struct offsets are therefore hard-coded in `lldb_pool.py`. They come from `build/offsets.c`, a separate probe compiled against the baseline headers (output in `build/offsets.txt`), and are re-checked on every walk by requiring `entry->index == slot` for all entries.
- Two side effects of the debugger were seen and handled:
  - The stops stretch wall time. With `control.tin` / `burst.tin` (delays of 1 s and 2 s) both delayed reports then ran before `memory_update()`. `control-dbg.tin` / `burst-dbg.tin` differ only in the delays (6 s and 12 s) and in the label text. See finding F1, which shows the same effect without a debugger.
  - With lldb's default terminal (0 rows, 0 columns) the process stopped with `EXC_BAD_ACCESS` in `add_line_screen`. `lldb_run.py` therefore points the process at its own 80x24 pty. This was seen once, was not preserved in a file, was not investigated and is not used as evidence for anything.

## Files

- Scripts: `control.tin`, `burst.tin`, `control-dbg.tin`, `burst-dbg.tin`, `burst-200k.tin`, `burst-1m.tin`, `delay-stale.tin`, `delay-fresh.tin`, `capture.tin`, `synthetic/large-below-40000.tin`, `synthetic/large-below.tin`, `synthetic/large-above.tin`.
- Tools: `run_pty.py`, `lldb_run.py`, `lldb_pool.py`, `compare.py`.
- Per run, under `runs/` or `synthetic/runs/`:
  - `<name>.runN.raw` raw terminal bytes, `<name>.runN.txt` derived readable copy, `<name>.runN.status` exit code and wall time.
  - `<name>.lldbN.pty.raw` raw terminal bytes under lldb, `.pty.txt` derived copy, `.snapshots.jsonl` debugger records, `.lldb.log` lldb's own output, `.crosscheck.txt` comparison report.
- Build record: `build/configure.log`, `build/make.log`, the two failed-attempt logs, `build/offsets.c`, `build/offsets.txt`.

## Notes

- The session was interrupted once, after the first and second runs existed. Afterwards every file was checked for completeness (no empty files, no leftover processes, binary hash unchanged), all `.crosscheck.txt` files were regenerated from the stored records, and `control`, `burst`, `delay-stale`, `delay-fresh`, `capture`, `large-below-40000`, `large-above` and both `-dbg` cross-checks were run again from fresh processes (`run3`, `lldb3`, `lldb2`). All matched the earlier runs byte for byte in their readable copies.
- The `.status` files of `control.run1/2` and `burst.run1/2` have no wall time because the wrapper did not print it yet. `run3` has it.
- `.lldb.log` and `.crosscheck.txt` contain absolute local paths, including the local account's home directory. Strip them before sharing outside.
- There is no lint or type-check step for this task. Nothing was committed, pushed or posted.
