# Quality Guidelines

> Code quality standards for backend development.

---

## Overview

<!--
Document your project's quality standards here.

Questions to answer:
- What patterns are forbidden?
- What linting rules do you enforce?
- What are your testing requirements?
- What code review standards apply?
-->

(To be filled by the team)

---

## Forbidden Patterns

<!-- Patterns that should never be used and why -->

- **Mismatched `printf` conversions in `tintin_printf*` / `show_*` helpers.** These variadic helpers carry no `__attribute__((format(printf, ...)))`, so the compiler never checks the arguments against the format. `src/data.c` (`#info memory`) passes `long long` totals to `%d`; above 2^31 they print negative (reproduced in `.trellis/tasks/12-13-investigate-info-memory/research/findings.md`, F2). Match conversions by hand: `%lld` for `long long`, `%zu` for `size_t`.

---

## Required Patterns

<!-- Patterns that must always be used -->

(To be filled by the team)

---

## Testing Requirements

<!-- What level of testing is expected -->

Offline runtime checks (no MUD connection), as used by the `investigate-info-memory` task. Its `research/run_pty.py` and `research/environment.md` are working examples.

- **Build from a `git archive` export of the commit under test**, never from the working tree, when the commit is not on the checked-out branch. Do not `make install`.
- **macOS + Homebrew pcre2:** plain `./configure && make` fails to find `pcre2.h`. Export `CPATH=/opt/homebrew/opt/pcre2/include LIBRARY_PATH=/opt/homebrew/opt/pcre2/lib` before configuring. `CPPFLAGS` does not work, because `src/Makefile.in` ignores it.
- **`tt++` needs a terminal.** It exits on a pipe (`tcsetattr` in `reset_terminal`). Run scripts through a pty wrapper with a hard timeout, and end every script with `#end`.
- **`#delay` scheduled during a script load measures from a stale clock.** `#delay` uses the cached `gtd->utime`, which only `utime()` advances. After a long `#loop` or `#system`, the delay is already overdue and fires on the first pulse, before the first `memory_update()`. Insert `#format {now} {%U}` before the `#delay` to refresh the clock.
- **A fresh clock is still not enough when the burst runs inside another `#delay` body.** Each pulse runs `delay_update()` before `memory_update()`, and `memory_update()` runs only on every 10th pulse. A delay that comes due while an earlier delay's body is running therefore fires on the next pulse, usually before cleanup. This happened in 12 of 15 runs on the PR #320 build and 9 of 10 on master (task `investigate-info-memory`, `research/patched/findings-patched.md`, F-P5). When a report must follow cleanup, schedule it from the end of the burst's own body: `#delay {1} {<burst>;#format {now} {%U};#delay {1} {#info memory}}`. That form showed the cleaned-up state in 3 of 3 runs on each build (`research/patched/runs/verify-main/`).
- **`#info memory` changes the pool while it prints, and so does capturing it.** Compare reports printed directly, at the same point in the schedule.

---

## Code Review Checklist

<!-- What reviewers should check -->

(To be filled by the team)
