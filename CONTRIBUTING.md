# Contributing to BloodCell

Contributions and reproducible bug reports are welcome. BloodCell is in early development.

## Before changing code

Read [AGENTS.md](AGENTS.md), [SECURITY.md](SECURITY.md) and [BUILD.md](BUILD.md). Use Blood v0.0.26 and keep modifications narrowly scoped.

- Do not introduce general filesystem write, network or process capabilities, write overrides, telemetry, file-content access, cleanup actions or arbitrary paths.
- Keep the scanner's native API metadata-only and its access flags read-only. Reject directory redirections and preserve the command-line argument rejection at application startup.
- Test with synthetic files only. Never include personal paths, names, scan snapshots or private screenshots in issues or commits.
- Localized UI strings belong in all three dictionaries; regenerate fixture.blood with `python3 make_fixture.py`, and verify the generated output.
- Run the checks described in [TESTING.md](TESTING.md), including the scanner integration test. For UI changes, also verify a real native window when possible.
- Update the changelog and documentation. Distinguish verified behavior from planned features.

## Reporting issues

Include Blood version, OS and architecture, build command, the relevant sanitized output, and steps to reproduce. For graphics issues, use screenshots of synthetic data or crop/redact private paths. For security concerns, avoid posting sensitive details publicly.

## License

Contributions are accepted under the [MIT License](LICENSE).
