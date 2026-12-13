# Contributing to RDM

Thank you for helping build **RDM — Rapid Download Manager**.

## Engineering Standards

1. **C++20 Portability:** Target GCC 12+, Clang 15+, and MSVC 2022 (`-std=c++20` / `/std:c++20`). Avoid C++23-only headers (`<expected>`, `<print>`) so Debian 12 (GCC 12) builds cleanly.
2. **Resource Safety:** Follow RAII strictly. Never leak file descriptors, curl handles, SQLite statements, or heap allocations.
3. **Security First:** Never disable TLS certificate or hostname verification (`CURLOPT_SSL_VERIFYPEER` / `CURLOPT_SSL_VERIFYHOST`). All external paths, filenames, URLs, and IPC payloads must pass through `rdm_security` validators.
4. **Testing:** Every core module, bug fix, and parser requires unit or integration tests in `tests/` passing under AddressSanitizer and UndefinedBehaviorSanitizer.
5. **No UI-Blocking I/O:** Network probing, segmented transfers, checksum computation, and database batch flushes run off the Qt GUI thread.

## Branching Workflow

- `main` — active integration branch (must always compile and pass `ctest`)
- `stable` — release-verified branch corresponding to version tags (`vX.Y.Z`)
- `feat/<name>` / `fix/<name>` — short-lived feature and bugfix branches

## Before Submitting

1. Configure and build with `cmake --preset linux-debug-asan` (or `linux-release`).
2. Run `ctest --preset linux-debug-asan --output-on-failure`.
3. Run `clang-tidy` on modified C++ sources.
