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
