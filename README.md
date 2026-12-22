# LFC-Windows

LFC **staff-only** native desktop client. Development 0.1.0-dev.1 (Transaction 001 portable/scaffold increment). Windows UI scaffold uses native Win32 controls; portable C++20 core consumes the exact reviewed Foundation dev.18 presentation header. No attendee mode, credentials, production access, network calls or operational records. Actual target compilation and clean Windows smoke test are still required.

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

Next 002 portable and native desktop framework/navigation; no protected operation until separately authorized Staff session integration.
