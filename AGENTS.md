This is a Blood package (`package.blood` + `.blood` files).
Run `blood guide` for syntax/laws, `blood guide std` for typed stdlib signatures, and `blood guide list` for all topics.
Run `blood check` and `blood test` after edits (both auto-sync disk).

Read SECURITY.md before changes. Preserve the exact motto “BloodCell — See everything. Touch nothing.” Never add a general write capability to the scanner or UI. No write overrides. No user file contents. Keep test fixtures synthetic. Run python3 make_fixture.py after dictionary changes, then blood check and blood test; on UI changes also verify native build and headless UI tests. See BUILD.md. Reject all command line arguments before opening UI; no host screenshot flags. Update CHANGELOG.md, README.md and ROADMAP.md with scope and verification. Distinguish planned features from tested functionality.

Windows builds: always include build-and-run.cmd in releases and direct the user to run it from PowerShell, not bare blood build. The repeated external ui / concurrencysal.h error is handled by initializing the MSVC developer environment first; never relax native package confinement or ExecutionPolicy. Build helper must stop on error and never launch a stale executable. Preserve BUILD.md instructions.
