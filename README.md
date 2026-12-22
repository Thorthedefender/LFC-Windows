# LFC-Windows

LFC **staff-only** native desktop client. Development 0.1.0-dev.11 (Transaction 011 encrypted offline venue queue). Windows UI scaffold uses native Win32 controls; portable C++20 core consumes the exact reviewed Foundation dev.18 presentation header. No attendee mode, credentials, production access, network calls or operational records. Actual target compilation and clean Windows smoke test are still required.

```sh
python scripts/build.py --candidate /path/to/foundation-candidate --output-dir dist/portable --mode portable
python tests/smoke.py /path/to/foundation-candidate
```

On a Windows developer computer with MSVC + Windows SDK or an approved MinGW cross compiler, build the actual development EXE:

```sh
python scripts/build.py --candidate /path/to/foundation-candidate --output-dir dist/windows --mode windows
```

Run the EXE with `--diagnostics` for staff-only availability, then without arguments for the native scaffold window. Use only local/test configuration; all dependencies and Foundation artifacts are hashed by the reviewed pin in `config/foundation-pin.json`. Test compiled outputs are not signed releases. Native Windows compiler, clean installation, DPI and accessibility/keyboard tests are not available in the current development environment, and will remain tracked as acceptance gates.

- [Scope plan](docs/BUILD_SCOPE_PLAN.md)
- [001 scaffold evidence](docs/transactions/001-WINDOWS_SCAFFOLD.md)
- [002 workspace evidence](docs/transactions/002-WORKSPACE.md)
- [003 Staff session and secure native adapters](docs/transactions/003-STAFF_SESSION.md)
- [004 typed API clients](docs/transactions/004-API_CLIENTS.md)

Portable staff workspace state checks compact/wide/scaling, lifecycle and denied navigation; Win32 source uses native reusable control layout, tab-order message loop, DPI and activation handlers. Actual OS compile, keyboard/dpi accessibility remain pending. Actual portable C++ TLS session verifies current Staff MFA, scoped membership, role hints and expiry against independently pinned Staff dev.16. SessionController removes navigation on failure/expiry. Native WinHTTP verified TLS and user-bound Credential Manager source, not invoked/compiled in current environment. Run python tests/session_api.py with Foundation and Staff dev.16 artifacts (isolated libcurl development adapter). Actual portable typed console commands from reviewed Staff 1.1 contract, delegated Reg desk/reconciliation/privacy with independent separate same-actor proof. Actual independent Staff+Reg TLS tests using pinned Staff dev.17 / Reg dev.16. 005 typed dashboard/operational views included. No live token entry, storage, device enrollment or production sign-in yet.

- [005 operational client evidence](docs/transactions/005-OPERATIONS.md): scoped typed directory, shifts, workboard and logistics dashboard against actual Staff development provider. WinHTTP GET adapter uses the OS trust store. Native UI wiring and target acceptance remain pending.

- [006 registration desk client](docs/transactions/006-REG_DESK.md): typed lookup, correction, pending cancellation, reissue and check-in; provider-authoritative receipt/replay. Actual portable C++ integration, not a native GUI or live admission claim.

The x64 **unsigned Windows EXE now cross-compiles** with the independently checksum-verified llvm-mingw toolchain (`config/windows-cross-toolchain.json`). Use `python tests/native_build.py /path/to/foundation-candidate /path/to/bin/x86_64-w64-mingw32-clang++` for reproducible PE and import checks. Static C++ runtime avoids private runtime DLL deployment. Windows device launch, input/accessibility and signed installer remain pending.

- [007 QR and badge hardware evidence](docs/transactions/007-BADGE_HARDWARE.md): exact MIT QR encoder, real Reg-signed fixture independent ZBar decode, bounded keyboard-wedge capture, native print-dialog/GDI adapter. No physical printer/scanner test or live badge claim.

- [008 program/vendor/inventory client](docs/transactions/008-PROGRAM_VENDOR_INVENTORY.md): scoped typed actual Staff program, rooms, approved vendor and inventory workflows; no local authoritative state.

- [009 finance client](docs/transactions/009-FINANCE.md): current Reg-owned reconciliation, two-person synthetic refund and scoped one-time synthetic export; no independent ledger or live funds.

- [010 restricted safety/announcements](docs/transactions/010-SAFETY_ANNOUNCEMENTS.md): Staff-owned report, restricted queue and encrypted narrative read, escalation, internal announce/retract. No external notification.

- [011 native offline venue queue](docs/transactions/011-OFFLINE_VENUE.md): owning Staff dev.18 gateway, bounded encrypted cache/queue, duplicate/recovery/revocation tests; Windows DPAPI/CNG source compiled and portable OpenSSL tests, no locally confirmed admission or real enrollment.
