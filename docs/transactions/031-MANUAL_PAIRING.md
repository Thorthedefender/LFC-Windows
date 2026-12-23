# 031 — Round 3 short manual ordinary staff pairing

Windows staff dev31 accepts the explicitly selected nine-digit short
manual challenge reserved for Windows staff (prefix 1), or the prior
43-character long challenge. The native masked input label now identifies
both formats. Strict access-token validation remains 43 characters;
the short format does not authorize a session directly. Current pinned
HTTPS certificate/SHA-256, exact private origin, TLS1.3, scope, session
expiry and owning policy remain unchanged. No QR or Master pairing added.

Exact Foundation63 source reference gateway and independently reviewed
Staff32/Reg27 artifacts passed actual C++ portable short and long
pairing, profile/scope/console/logistics, wrong trust, replay, logout and
denials alongside the updated Android Java client. The new separate
manual-pairing evidence pin is verified in the local test runner when
the new source is supplied; the existing Foundation62 account-gateway
pin remains authoritative for the prior immutable sequence8 cohort.
New signed coordinated provider release and physical Windows acceptance
remain separate. No production, native installation, GitHub Actions,
privilege changes or credentials persisted.

Verification uses the pinned LLVM-MinGW and static Schannel curl
toolchain for target-format Windows builds; portable compilation alone
is not physical Windows acceptance.

Exact builds repeated byte-identical: portable SHA-256
`99dff53905f05d3e9a101ccb3c957b58f7cc743fa2ed65cea8735710018fc240`;
x64 PE SHA-256
`b250454dde680f0f5458f6b28de87870d447978759419e800b2b6461f731cb4b`.
The slower development host exceeded the former 120-second total native
compile deadline; bounded native limit raised to 300 seconds (portable
limit unchanged), rerun passed. Verified exact pinned static Schannel
curl SHA-256
`231398da633930727b4f9cc239643a311033cb74b057304665eae146ed886982`.
