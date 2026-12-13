# Diagnostic approach

Use an isolated export of the baseline. Run an idle control and a local-variable burst with the same reporting schedule. Compare direct output first, then test capture or reformatting separately if relevant.

At a paused, consistent snapshot, compare the number of free indices with the number of marked entries and check uniqueness and bounds. Compare live capacity and used bytes with sums over live entries. Check the formatting path if a correct total reaches the printer but the displayed value differs. Trace the first divergent update if the internal state is inconsistent.

Prefer debugger observations over extra output inside the allocator. Additional commands can perturb the pool. Label any synthetic large-value format test separately from a real workload. Keep the checkout and installed binary untouched.
