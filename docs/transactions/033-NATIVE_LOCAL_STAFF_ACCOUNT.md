# 033 — Windows32 invited native Staff account

Round 3 separates the home screen’s **Staff account sign-in** and
**Pair test account** actions. Closing/cancelling a connection returns
to the home workspace; the Win32 message loop now preserves the intended
reconnect-selection exit code and can reopen the registered window class.
The existing explicit `test` command still opens paired mode;
`--local-account` opens the new limited invited Staff account dialog.
Signed offer checks and staging-only actions remain separate. Paired
Staff HR, logistics, Reg desk, finance and offline admission retain
their existing independent permissions and provider proofs.

The local Staff account dialog obtains the explicit private HTTPS
address, locally selected public DER certificate, independently
confirmed SHA-256 fingerprint, invited synthetic test login, passphrase
and current six-digit authenticator code. The same pinned TLS 1.3 wire
verifies origin, public certificate/host/SPKI, with no external origin,
proxy, redirect, OS trust edit or lower security fallback. The exact
reviewed native Staff capability and org/event are checked before
sending credentials. Old pairing-only hosts deny this local mode
before password or TOTP delivery. The masked fields and transient
buffers are cleared; no password, authenticator code, token or
persistent account session is saved. Public DER certificate selection
is local disk/removable media only; no real identity data.

After login, the separate workspace shows the current handle and
ordinary role with verified MFA. Refresh checks the owning account
again and retrieves the bounded typed volunteer shift list only when
the current Staff policy permits. Request requires explicit review of
the exact selected shift, a new owning list check and a provider
request receipt; pending is not an assignment. Registration-desk or
badge-operator accounts cannot use this lane for Reg, HR or Master
operations. Password rotation requires current/new/confirmed passphrase
and fresh TOTP. The provider revokes both native Staff account
audiences, and the app clears local access even on an uncertain change.
Logout clears the memory-only session regardless of network result.
Only separate existing paired test accounts can enter the other
Staff workspaces; native local Staff cannot produce the paired marker,
a Registration proof or privileged account. Native Win32 controls and
background bounded request handling are cross-compiled, not physically
executed on Windows in this transaction.

## Pins and validation

The host account contract is Foundation 021.22
`a270df3fe08ad6b8f7ec16d2b25fd8d75a31d249` (host gateway source SHA-256
`3ab01201f45a3a6da94810a738d04c2abf66c050821496636f0dc71ac48c3466`)
and exact Staff36
`daa0ac88bceeb80f63a0defde0839952d3f9e475`. F65/F18, Reg30 and
other consumer contracts remain pinned; paired witness Website34 pin
updates to the actual current cohort.

The independent local unit checks unknown capability before secret,
wrong scope, password uncertainty, wall/monotonic rollback/expiry
and logout. Actual reviewed host C++/OpenSSL TLS probes cover both
enabled and historical pairing-only fixtures, wrong fingerprint,
one-use MFA replay, invited account, scoped shifts, stale selection,
idempotent owning shift request, restricted role denial, rotation,
fresh login and logout. Full signed paired ecosystem checks cover
the original Windows HR/department/role, typed desk/finance, fixed
device offline lease and replay along with exact Android27 and
owning Staff/Reg/Website/Master fixtures. The portable diagnostic
and unsigned native x64 PE build are independently built; actual
Windows UI, DPAPI/CNG enrollment, persistent owning account data and
physical bench acceptance remain pending. No production or official
signing.

Exact reproducible unsigned x64 PE SHA-256:
`a535bebf18e57a982849df52c09b5386ff60b1f0c1849cf4323bd80b939e9ca5`.
Portable diagnostic SHA-256:
`a9195b00750a999d253fc752f5b5d9564c7f59ec823cef4a9d553693b49fd01f`.
Native PE32+ 0x8664 and OS-only imports verified with the exact pinned
static Schannel libcurl build; no target installation.
