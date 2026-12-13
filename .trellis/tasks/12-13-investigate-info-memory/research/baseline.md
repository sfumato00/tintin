# Upstream evidence

Source anchors refer to `f640973a11e6012dfcb5d27d25cc876618ea7c00`. The checked-out feature branch has different line numbers.

- [Maintainer comment](https://github.com/scandum/tintin/pull/320#issuecomment-7670242195) and [PR workload](https://github.com/scandum/tintin/pull/320). The original benchmark used an older base. Start with direct output because capturing it into a variable may allocate strings.
- `src/data.c:1656–1747` accumulates sizes in `long long` and prints several through `%d`. `src/show.c:547–574` passes the format and variadic arguments to `vasprintf` after an optional REFORMAT event. The type mismatch warrants checking. Its connection to the reported symptom remains unknown.
- `src/data.c:1685–1706` sums capacity and length for live entries, while ALLOC LEN prints the entire list length. `src/data.c:1713–1731` walks free indices. A large ALLOC LEN after cleanup can be consistent with this definition.
- `src/memory.c:561–586,637–684` marks and reuses free entries. `src/update.c:1094–1105` disposes pending sessions and nodes. Verify cleanup timing before comparing counters.
