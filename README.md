# BloodCell

**See everything. Touch nothing.**

English · [Русский](README.ru.md) · [Français](README.fr.md)

Version 0.1.0 | MIT | Blood 0.0.26 | Early development

BloodCell is a native disk space visualizer written in [Blood](https://github.com/anomalyco/blood). It explores storage through file and directory metadata, without reading file contents or offering operations that modify scanned files.

## Screenshots

BloodCell 0.1.0 running on Linux after a real root-filesystem scan.

![Linux — sunburst chart](docs/screenshots/linux-chart.webp)

![Linux — directory list](docs/screenshots/linux-list.webp)

## Features

- Interactive hierarchical sunburst chart, size-sorted list and combined vertical view.
- Local volume selection, clickable path and folder navigation.
- On-demand scanning with object count, skipped entries and cancellation.
- Logical and allocated sizes tracked independently; hard links counted once.
- English, Russian and French interface; light and dark themes.
- Chart depth controlled by the −/+ buttons. The mouse wheel over the chart does not change depth.
- Scan results are held in memory. No cleanup, deletion, export, telemetry, settings persistence or snapshots.

## Platform status

| Platform | Status |
| --- | --- |
| Windows x64 | Previous 0.1.0 build launched and scanned real NTFS storage in user testing; final input/build changes need retesting. |
| Linux x64 | Native build, graphical window and real root-filesystem scan confirmed by user testing (580,417 objects). |
| macOS | Not verified. |

Windows currently scans local NTFS drive letters only. Linux does not cross into other mounts. The scan is not an atomic snapshot and its totals may differ from OS-reported usage.

## Build and run

This repository contains source code, not prebuilt executables. Install **Blood v0.0.26** from its [official release](https://github.com/anomalyco/blood/releases/tag/v0.0.26) and add it to PATH. Windows requires Visual Studio C++ build tools and a Windows SDK.

From PowerShell in the project directory:

```powershell
.\build-and-run.cmd
```

The script discovers the MSVC x64 developer environment, resolves dependencies and builds the application before launching. No change to PowerShell execution policy or compiler confinement is required. If compilation fails, the script does not launch an old executable.

### Linux

With Blood and the native UI dependencies installed system-wide, run from the project directory:

```bash
mkdir -p "$HOME/.local/bin"
blood pkg lock &&
blood build bloodcell.main -o "$HOME/.local/bin/BloodCell" &&
"$HOME/.local/bin/BloodCell"
```

This also avoids execution restrictions on FAT32 removable storage mounted with `showexec`. No elevated privileges are needed for building or running BloodCell itself. See [BUILD.md](BUILD.md) for dependencies, manual build procedures and the optional compiler wrapper for a nonstandard wgpu-native installation. Dependency locking is performed by Blood; no lockfile has been fabricated.

## Usage

Select a local volume, start scanning and navigate the tree when results are available. Use the depth buttons and three view modes. Lists are paginated; very small chart sectors may be omitted from the visualization but their scanned entries remain available through the list.

## Security and limitations

BloodCell deliberately exposes no general filesystem write, network or process capability to the application. Its narrow native scanner enumerates metadata, rejects directory redirections and does not open ordinary files to read contents. Native libraries run with the process privileges; full operating-system isolation from writes has not been demonstrated. BloodCell is not a forensic write blocker. No snapshot saving is implemented in 0.1.0.

See [SECURITY.md](SECURITY.md) for the policy and [TESTING.md](TESTING.md) for verified results and remaining checks. Scanning currently shares the UI loop; very large directories may cause pauses. Anti-aliasing, adaptive sector gaps, finer rendering and a background worker are planned for 0.2.0.

## Project

- [Roadmap](ROADMAP.md)
- [Changelog](CHANGELOG.md)
- [Contributing](CONTRIBUTING.md)
- [Build instructions](BUILD.md)
- [Dependency versions](DEPENDENCIES.md)
- [Testing](TESTING.md)

## License

BloodCell is licensed under the [MIT License](LICENSE). Blood and its dependencies retain their respective licenses: [Blood license](LICENSE-Blood), [third-party notices](THIRD-PARTY-NOTICES.md).
