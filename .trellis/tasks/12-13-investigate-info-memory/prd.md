# Investigate unexpected `#info memory` output

## Goal

Give the upstream maintainer a reproducible explanation of anomalous memory statistics, or a precise account of what is still missing to reproduce them.

## Background

In [the review of PR #320](https://github.com/scandum/tintin/pull/320#issuecomment-7670242195), scandum reported unusual output without naming a field or providing a transcript. The PR addresses retention of idle strings. Its workload can exercise the counters, but retention alone does not establish a reporting defect.

## Requirements

- R1. Establish a clean baseline on upstream master at `f640973`, without the pool release patch. Compare idle output with a repeatable offline workload before and after deferred cleanup.
- R2. Check reported values against the corresponding internal state at the same observation point. Investigate display formatting, accounting semantics and inconsistent pool state separately.
- R3. Preserve a small, shareable evidence package under this task. Mark any link to the maintainer's exact symptom as unconfirmed unless supported by matching evidence.
- R4. (Added 2026-12-13, round 2.) Repeat the investigation on the PR #320 build, which the maintainer was most likely reviewing. Use `f640973` with the PR diff applied as the primary build, so the baseline runs serve as its control. Compare each field with the baseline, including the three fields the patch adds. Cover the patch's thresholds and the paths it introduces, which are release, compaction and reuse of empty slots. Use a Linux build where possible, because `malloc_trim` is compiled only for glibc.

## Acceptance criteria

- [x] R1. Record the commit, OS, compiler, build commands, runnable input and raw output for the control and workload.
- [x] R2. For each discrepancy, show the field, expected value and derivation, actual value, repeatability and earliest supported source location.
- [x] R3. A second run reproduces the reduced case and supports the diagnosis. If the symptom cannot be reproduced or attributed, document the tested cases, limits and specific missing evidence, and mark the diagnosis unresolved.
- [x] R3. Provide a short English summary suitable for upstream review.
- [x] R4. Record commit, patch hash, build commands and binary sha256 for each patched build. Leave the round 1 baseline files unchanged, except `research/upstream-summary.md`, which the last R4 criterion requires updating. Its round 1 text is kept in `research/patched/upstream-summary.round1.md` and in commit `766a4b3`.
- [x] R4. For each workload, write down the predicted value of each field before running, then record the actual value and whether it matches. Check every displayed value against internal state with the patch's own invariants, and report each discrepancy in the R2 format.
- [x] R4. Reproduce each discrepancy from a fresh process. State whether the finding holds on Linux, holds only on macOS, or was not tested on Linux.
- [x] R4. Update the English summary to cover both builds. Any link to the maintainer's symptom stays unconfirmed unless matching evidence supports it.

## Out of scope

Changing product code, redesigning the allocator, tuning cache thresholds, updating PR #320 or posting to GitHub. A confirmed fix can be scoped separately.
