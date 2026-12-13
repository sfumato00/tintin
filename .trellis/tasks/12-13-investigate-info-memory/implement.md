# Investigation checklist

- [ ] Confirm the baseline and review research/baseline.md. Export to a fresh temporary directory and build locally without installing.

```sh
base=f640973a11e6012dfcb5d27d25cc876618ea7c00
work=$(mktemp -d)
git archive "$base" | tar -x -C "$work"
(cd "$work/src" && ./configure && make)
```

- [ ] Prepare offline control and burst scripts under task research. Start with 20,000 calls to an alias that creates a local variable, as in PR #320. Include a delayed report and exit.
- [ ] Run `"$work/src/tt++" "$task_dir/research/control.tin"` and `"$work/src/tt++" "$task_dir/research/burst.tin"` with task_dir set to the absolute task directory. Preserve raw output and environment details.
- [ ] Follow design.md to cross-check each suspect value. Reduce any failing input and repeat from a fresh process.
- [ ] Review the evidence against the PRD. Save findings and an English summary locally. If inconclusive, identify the exact transcript or environment details needed from upstream.

# Round 2 checklist (R4)

- [ ] Build P1 and P2 under the scratchpad, plus L1 in a Debian container. Copy the logs, patch and sha256 files into `research/patched/build/`.
- [ ] Port `compare.py`, `lldb_pool.py` and `lldb_run.py` into `research/patched/` for 17 fields, legal NULL slots, the new offsets and the patched invariants in design.md. Check the ported tools against the P1 idle control before using them on anything else.
- [ ] Write predictions before each run, into `research/patched/predictions.md`:
  - `p-control`: idle.
  - `p-below-keep`: 1,000 calls, 4,000 frees. Nothing is released.
  - `p-release-nocompact`: 5,000 calls, 20,000 frees. 15,904 released, EMPTY 15,904, no compaction.
  - `p-burst`: 20,000 calls. 75,904 released, then one compaction: ALLOC LEN 4,345, FREED LEN 4,096, EMPTY 0, COMPACTED 1, ALLOC MAX and FREED MAX 8,192.
  - `p-gate`: a second burst inside the 10 s gate, then 15 s idle. Hypothesis: EMPTY stays high and COMPACTED stays at 1.
  - `p-reuse`: release without compaction, then allocations that reuse the empty slots.
- [ ] Run each case on P1 with direct output (three runs) and under lldb (at least two runs). Run P2 and L1 with direct output.
- [ ] Reduce and re-run any discrepancy from a fresh process.
- [ ] Write `research/patched/environment.md`, `findings-patched.md` and an updated `upstream-summary.md`.
