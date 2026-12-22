# Windows fixture testing and distribution runbook

Use independently verified Foundation dev18, Staff dev18 console and separate offline gateway, Reg dev16, and the integrated Website developer fixture. Start Website dev15+ developer stack with Staff dev18/Reg dev16; the script prints Windows fixture JSON path and local private synthetic Staff/Reg proof file paths. Keep all services on literal loopback. On an isolated Windows testing machine, explicitly trust only the generated disposable test certificate through a test environment's trust configuration, never turn off TLS verification or install a broad trust anchor on a production machine. Native WinHTTP performs strict OS certificate/hostname validation. Test fixture clock is synthetic and the app enforces bounded local expiry. Default EXE never runs fixture operations without explicit config/sign-in.

## Target checks still required
- Launch native x64 EXE in isolated Windows 10/11; verify native keyboard, screen reader, DPI scaling and window lifecycle; role selection, scoped denial and no stale records after sign-out. Synthetic operations only. Test IDs generated via OS, reuse stable operation ID for unknown delivery.
- Test actual selected printer and scanner with one synthetic badge, verify print dimensions, quiet zone, queue submission vs physical completion, reissue and revocation. No real badge or attendee. Never accept offline pending as confirmed admission.
- Offline: enroll isolated test device, issue short lease, disconnect network, queue test scans, reload encrypted cache, reconnect, reconcile exact Reg receipt and verify duplicate/revoke/expired lease. Actual DPAPI user isolation, backup/recovery and device loss required. Retain pending receipts until reconciled; do not overwrite existing queue or export plaintext. Windows fixture storage is in the config directory's encrypted-device subdirectory.
- Perform authorized on-device UI performance and real venue network drills; production configuration, real identity and session enrollment, cases requiring actual fiscal/safety/privacy policy, and signed installer remain separate owner gates.

## Development package verification and rollback
The test packager produces a ZIP of the unsigned EXE, synthetic readme, Nayuki MIT and LLVM toolchain notices; creates a disposable Ed25519 signature of its exact manifest. Key is public test-only trust anchor; verify its published fingerprint through an independent channel, never treat a bundled key alone as official trust.

```sh
python scripts/test_package.py pack --exe dist/windows/lfc-windows-0.1.0-dev.12.exe --version 0.1.0-dev.12 --commit EXACT_REVIEWED_SOURCE_SHA --llvm-license /path/to/llvm-mingw/LICENSE.TXT --out /path/to/new-package
python scripts/test_package.py verify --package /path/to/new-package --trusted-public-key /path/to/independently-trusted-test-public-key.bin --version 0.1.0-dev.12 --commit EXACT_REVIEWED_SOURCE_SHA
python scripts/test_package.py stage --package /path/to/new-package --trusted-public-key /path/to/independently-trusted-test-public-key.bin --version 0.1.0-dev.12 --commit EXACT_REVIEWED_SOURCE_SHA --root /path/to/private-test-staging
python scripts/test_package.py select --trusted-public-key /path/to/independently-trusted-test-public-key.bin --version 0.1.0-dev.12 --commit EXACT_REVIEWED_SOURCE_SHA --root /path/to/private-test-staging
```

Selection writes a verified current pointer only, never installs or launches. To roll back select the earlier exact verified staged version with its independently trusted test key; do not downgrade provider schemas or discard existing device receipts. Official Authenticode signed EXE/installer, trust anchor custody, update channels, production deployment and legal/compliance approval remain Thor's decisions. No external payment or data export; no automatic GitHub Actions.

For an isolated offline restart, record the displayed synthetic actor/device IDs when the lease is issued. Use **Offline cache recovery**, enter only those IDs, load the current-user DPAPI-protected file, and queue scans as pending. No fresh online credentials are cached; no other staff operation is available. After reconnection sign in again with fresh same-actor proofs, load the same cache and reconcile. Expired/revoked cache cannot admit or enqueue; never treat a local match as authorized entry.
