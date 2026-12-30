# 041 — Staff Windows dev.34 candidate identity

R4-08 / R4-17 / R4-19. Separate the Round 4 native workboard, shift
and program read-directory source from the exact published dev.33
artifact. All 44 observed remote branch tips declared dev.1–33; no
tags returned by git ls-remote and no repository releases listed.
174 exact tracked parent inputs (README, config, src, scripts, tests,
third_party) matched parent e70582b6cdd57a7dac186b32a123e65cf05170d7.
The source version, intended native filename, portable filename and
current README label now identify dev.34. Historical dev.33 evidence
and all existing provider and Foundation pins remain untouched.

The existing portable smoke passed using exact pinned Foundation18
core and shared archives. Two separate retained portable TEST builds
were byte-identical (22376 bytes, SHA-256
1739025a24a3770a7950280be3156bebef14ca8e436fa0d6a9a9f34f3c056dcb).
The diagnostic reports dev.34, TEST, staff-only, unauthenticated and
network disabled. Two compile-free candidate identity checks passed.
The earlier 21 presentation checks are historical, not rerun here.

Native Windows build is not yet performed. The previous isolated
native toolchain workspace is absent: approved LLVM/MinGW archive
20261117, curl source 8.24 and pinned static Schannel library must be
restored/rebuilt from independently reviewed exact bytes; do not
substitute unpinned inputs. Actual Windows EXE, device testing and
coordinated provider review remain separate. No signing, release,
CI, installation, host changes or deployment.
