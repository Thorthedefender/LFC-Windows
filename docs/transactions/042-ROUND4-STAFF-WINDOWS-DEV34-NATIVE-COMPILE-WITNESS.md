# 042 — Staff Windows dev.34 native compile witness

Thor separately approved exact restore and unsigned compilation on
December 29, 2026 at 20:18:07 CST. Source parent
2e8b7cffed46f1667787d5ac9f82d9c893e8ad2f; all 175 tracked README,
source, config, scripts, tests and third_party inputs matched Git blobs
before compilation.

Restored the exact approved LLVM-MinGW 20261117 UCRT Linux x64 archive
(84103316 bytes, SHA-256 e7a15a49a2ea95e9f3d8a9d0cfabe5052a4b10fb4777cc54de5a8c27b64bb701)
and curl 8.24.0 source (3043492 bytes,
fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174).
Foundation's existing exact offline build script
(blob bcdbcf9c8f2170265fb48238fd0e4e31124d2de8) reproduced the pinned
1062074-byte static Schannel library (SHA-256
231398da633930727b4f9cc239643a311033cb74b057304665eae146ed886982).
Exact existing Foundation18 core/shared inputs verified. No provider
or trust metadata, source or runtime configuration changed.

Two fresh compile/link runs through existing scripts/build.py passed
without an update fixture. Both local unsigned EXEs
lfc-windows-0.1.0-dev.34.exe matched byte-for-byte: 3937280 bytes,
SHA-256 5717901c55de1b8bdcbedac89ce509bfaafe04852c349c4acb8d163959ade44d.
Static PE inspection confirmed PE32+, x86-64, 14 sections, console
subsystem (3), timestamp zero, empty certificate table and expected
OS imports (USER32, WINHTTP, ADVAPI32, CRYPT32, bcrypt);
no dynamic libc++, libunwind or libcurl dependency. An actual Windows
application launch and rendering has not been witnessed. Prior published
dev.33 remains untouched. No application execution, installation,
signing, distribution, CI, credential use, network change or deployment.

This is a compile-only artifact witness; previously counted portable
fixtures remain distinct from physical acceptance. No additional
distinct functional test count. Coordinated provider dependency review,
Tower TEST staging and actual native acceptance remain pending.
