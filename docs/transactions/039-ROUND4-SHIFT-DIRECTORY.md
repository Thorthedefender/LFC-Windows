# 039 — Round 4 native shift directory and selection labels

R4-08/17 local engineering: actual Windows Staff shift workspace read and
ordinary shift picker now expose exact shift and department references,
including otherwise identical name/time/capacity entries. Returned shifts
are grouped by UTC start day, ordered by start and exact reference, retain
exact start/end timestamps (including midnight crossing), and show count
and explicit empty state. Maximum capacity remains advisory.

The existing first-100 retained subset, expiry, authorization hints,
selection value IDs, complete-list holds and provider-side confirmation
and assignment checks are unchanged. The same selected row is still
reviewed and rechecked by the owning provider; this is not a change in
authority or execution. No shift request or assignment is made here.

Portable compile with current source, fixture read-only console response:

```sh
g++ -std=c++20 -O0 -ffunction-sections -fdata-sections -Isrc tests/round4_shift_directory.cpp src/api/{shift_workspace,operations,console,json,program}.cpp -Wl,--gc-sections -o /tmp/round4-shift-directory
/tmp/round4-shift-directory config/staff-console-v1.json
```

Six baseline failures reproduced; eight checks pass after repair. Existing
six-workboard-check portable suite also passes. Source-level local fixture
only, not physical Windows or host acceptance.
