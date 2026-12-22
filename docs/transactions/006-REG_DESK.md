# 006 — Registration desk typed client

Staff-only typed attendee summary, revisioned name adjustment, cancellation request for pending order, badge revision/reissue and scan receipt. Separate same-actor Reg proof remains mandatory; no patient/attendee credential mode or local authoritative admission. Operation UUID must remain stable for safe replay, and a delivery-only receipt is never treated as a confirmed action. Provider conflicts and unavailable results remain explicit.

Compiled portable C++ integration uses actual pinned Staff dev.17 and Reg dev.16: lookup, correction, revoked old badge denial, revised credential scan, exact replay and tamper conflict, mismatched proof denial. Native GUI interaction, hardware, paid ticket adjustment policy, and production acceptance remain open. Roll back by reverting this source commit; no provider migrations. No Actions.

Target compilation: digest-verified LLVM-MinGW 20261117 (LLVM 23.1.6) official archive, x64 PE32+ cross-build with statically linked C++ runtime. Verify with tests/native_build.py; actual Windows launch/driver/keyboard and official signing still pending. The SDK and toolchain aren't redistributed.
