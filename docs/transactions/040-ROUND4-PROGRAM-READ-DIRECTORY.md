# 040 — Round 4 Staff Windows program read directory

R4-08 / R4-17: the existing program overview shows room and application
references, places scheduled items in chronological UTC day groups with
a stable item-reference tie break, and displays each exact item/application/
room reference alongside the original names, status, revision and start/end.
Empty sections are explicit; limited projections retain their existing
incomplete notice and reference fallback. This is a display-only copy:
the owning snapshot, action picker, review, authority and provider are
unchanged.

Verified 172 exact tracked source/config/test/build/third-party inputs
against parent 903609f0bc8099f06fcaa9828a38a82b3b67afeb. The first portable
compile included a native presentation dependency outside this fixture;
the portable object set excluded the unrelated session controller and CURL
transport. Five of seven new fixture checks reproduced the prior display
deficiencies; all seven passed after the repair, using the actual
ProgramWorkspace load entry point and a read-only synthetic projection.
The existing six workboard and eight shift checks also passed (21 total).
No native Windows executable build, actual device/host access, account,
signature, deployment or GitHub Actions.
