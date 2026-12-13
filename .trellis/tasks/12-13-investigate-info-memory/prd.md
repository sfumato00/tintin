# Investigate unexpected `#info memory` output

## Goal

Give the upstream maintainer a reproducible explanation of anomalous memory statistics, or a precise account of what is still missing to reproduce them.

## Background

In [the review of PR #320](https://github.com/scandum/tintin/pull/320#issuecomment-7670242195), scandum reported unusual output without naming a field or providing a transcript. The PR addresses retention of idle strings. Its workload can exercise the counters, but retention alone does not establish a reporting defect.

## Requirements

- R1. Establish a clean baseline on upstream master at `f640973`, without the pool release patch. Compare idle output with a repeatable offline workload before and after deferred cleanup.
- R2. Check reported values against the corresponding internal state at the same observation point. Investigate display formatting, accounting semantics and inconsistent pool state separately.
- R3. Preserve a small, shareable evidence package under this task. Mark any link to the maintainer's exact symptom as unconfirmed unless supported by matching evidence.

## Acceptance criteria

- [x] R1. Record the commit, OS, compiler, build commands, runnable input and raw output for the control and workload.
- [x] R2. For each discrepancy, show the field, expected value and derivation, actual value, repeatability and earliest supported source location.
- [x] R3. A second run reproduces the reduced case and supports the diagnosis. If the symptom cannot be reproduced or attributed, document the tested cases, limits and specific missing evidence, and mark the diagnosis unresolved.
- [x] R3. Provide a short English summary suitable for upstream review.

## Out of scope

Changing product code, redesigning the allocator, tuning cache thresholds, updating PR #320 or posting to GitHub. A confirmed fix can be scoped separately.
