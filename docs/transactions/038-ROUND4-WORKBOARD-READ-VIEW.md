# 038 — Round 4 native workboard read view

R4-08/R4-17 local engineering slice. The Windows workboard groups returned
tasks into in-progress, assigned, and history, with per-group returned-row
counts and exact task references so duplicate names are distinguishable.
Empty task, notice and inventory projections are explicitly labeled. The
limited-response warning remains, and no action or selection logic, snapshot
contents, transition rules, permissions, or API contracts are changed.
Grouping does not recover tasks omitted by an earlier provider; Staff 014.17
prioritizes actionable work in the owning bounded response.

Portable fixture test runs the real C++ WorkboardWorkspace load path with
the existing console contract and a read-only transport fixture. One of six
checks passed at baseline; all six passed after the repair, including older
provider ordering, duplicate titles, limits, empty sections and refresh.
No actual Windows installation, network, login or mutation.

```sh
mkdir -p local-check
g++ -std=c++20 -O0 -ffunction-sections -fdata-sections -Isrc \
  tests/round4_workboard_view.cpp src/api/workboard_workspace.cpp \
  src/api/operations.cpp src/api/console.cpp src/api/json.cpp \
  -Wl,--gc-sections -o local-check/round4-workboard-view
local-check/round4-workboard-view config/staff-console-v1.json
```

Native device and end-to-end acceptance remain pending.
