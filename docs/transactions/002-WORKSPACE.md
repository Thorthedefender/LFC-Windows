# Windows 002 — Staff workspace lifecycle and native control source

LFC-owned portable Workspace composes exact Foundation staff navigation/lifecycle. Explicit native controls metadata, compact/wide scaling, suspend/resume/close, and fail-closed staff navigation without verified backend session. Native Win32 source now separate control/window module with reusable child control creation, resize layout, DPI change, activation lifecycle, standard tab traversal and disabled protected controls. No staff workflow or local roles unlocked in this increment.

`python tests/smoke.py /path/to/candidate` compiles portable application twice, verifies reproducible output and runs actual C++ test for compact/wide/DPI model, lifetime and denial. Native Win32 compiler/OS host still absent; real EXE, DPI layout rendering, keyboard/screen reader tests remain unverified. No fake UI screenshot or target claim. Retain prior verified dev.1 portable artifact for rollback. No Actions or production.
