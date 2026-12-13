# Diagnostic approach

Use an isolated export of the baseline. Run an idle control and a local-variable burst with the same reporting schedule. Compare direct output first, then test capture or reformatting separately if relevant.

At a paused, consistent snapshot, compare the number of free indices with the number of marked entries and check uniqueness and bounds. Compare live capacity and used bytes with sums over live entries. Check the formatting path if a correct total reaches the printer but the displayed value differs. Trace the first divergent update if the internal state is inconsistent.

Prefer debugger observations over extra output inside the allocator. Additional commands can perturb the pool. Label any synthetic large-value format test separately from a real workload. Keep the checkout and installed binary untouched.

# Round 2: PR #320 build (R4)

- Builds. Each is a fresh export, configured with the same `CPATH`/`LIBRARY_PATH` setup as round 1. Record the sha256 of each binary.
  - P1 (primary): `f640973` plus `git diff a4710ab f51be57` applied with `git apply`. The patch applies cleanly. Only the patch differs from the round 1 baseline, so the baseline runs are its control.
  - P2: `f51be57`, which is the PR head as is. Its base, `a4710ab`, is behind `f640973`. Direct output only. Investigate further only if P2 diverges from P1.
  - L1: P1 built with gcc in a Linux container (Docker Desktop, linux/aarch64, Debian). This is the build that compiles `malloc_trim`. Direct output only.
- Static facts already checked:
  - `gtd->memory` comes from `calloc` (`src/memory.c:53` at `f640973`), so the new counters start at zero.
  - Outside `memory.c` and `data.c`, no code indexes `memory->list[]` or `memory->free[]` or reads `str_data->index`.
- Tooling must change before patched results can be trusted. Make the changes in copies under `research/patched/` and leave the round 1 tools as they are.
  - Reports have 17 fields: EMPTY LEN, RELEASED and COMPACTED were added.
  - NULL list slots are legal.
  - Re-derive the struct offsets from the patched `tintin.h`.
- Patched invariants, checked at each print:
  - `empty` == number of NULL slots in `list[0..list_len)`.
  - `free_full` == number of non-NULL targets in `free[0..free_len)` == number of entries flagged FREE.
  - Every NULL slot index appears exactly once in `free[]`.
  - `free[0..free_low)` point only to NULL slots.
  - `entry->index == slot` for every non-NULL entry, especially after compaction.
  - FREED LEN == `free_full` + NULL slots in the queue.
- Thresholds (`src/memory.c` in the patch):
  - `STR_POOL_KEEP` 4096 and `STR_POOL_COMPACT_MIN` 65536.
  - Compaction also needs `empty > list_len / 2` and at least 10 s since the last compaction.
  - Release and compaction run only from `memory_update()`, and compaction only on a call that released something.
- Always refresh the clock with `#format {now} {%U}` before a `#delay`, so the round 1 finding F1 does not mask the results.
