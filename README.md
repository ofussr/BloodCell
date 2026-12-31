<img src="assets/BloodCell.svg" width="96" height="96" alt="">

# BloodCell

**See everything. Touch nothing.**

English · [Русский](README.ru.md) · [Français](README.fr.md)

Version 0.2.0 | MIT | Blood 0.0.26 | Early development

BloodCell is a native disk space visualizer written in [Blood](https://github.com/anomalyco/blood). It explores storage through file and directory metadata, without reading file contents or offering operations that modify scanned files.

## Screenshots

BloodCell 0.1.0 running on Linux after a real root-filesystem scan.

![Linux — sunburst chart](docs/screenshots/linux-chart.webp)

![Linux — directory list](docs/screenshots/linux-list.webp)

## Features

- Interactive hierarchical sunburst chart, list sorted by allocated size and combined vertical view.
- Local volume selection (on Linux including a separate `/home`), clickable path and folder navigation. The Refresh button finds drives plugged in later; a drive that does not answer delays neither the window nor the others.
- One continuous scrolling list, whatever the number of items in the folder.
- On-demand scanning in a separate thread with object count, skipped entries and cancellation; a slow disk does not freeze the window.
- Chart, order and percentages use allocated size, so sparse files are not overstated; logical size is shown alongside. Hard links counted once.
- English, Russian and French interface; light and dark themes.
- Items too small to draw are merged into a grey “Other” sector; hovering shows how many there are and their size.
- Scan details are folded under ▼: skipped entries by reason and the space the program cannot see. An incomplete result stays visible.
- Chart depth controlled by the −/+ buttons. The mouse wheel over the chart does not change depth.
- Scan results are held in memory. No cleanup, deletion, export, telemetry, settings persistence or snapshots.

## Platform status

| Platform | Status |
| --- | --- |
| Windows x64 | 0.2.0a5 built and tested by the user on real NTFS drives, one with 391.6 GB in use; 508,570 objects took about 20 seconds. 0.2.0 is the same program plus its icon, which has not been seen on Windows yet. 175 % and 200 % display scaling tested with 0.2.0a1. |
| Linux x64 | Native build, graphical window and real root-filesystem scan confirmed by user testing of 0.1.0 (580,417 objects). 0.2.0 built and exercised in a virtual display only. |
| macOS | Not verified. |

Windows currently scans local NTFS drive letters only. On Linux each local volume is scanned separately, without crossing into other mounts. OneDrive files are counted by the space they occupy on the disk and are not downloaded; on Windows this was confirmed with an imitation of a cloud client (`tests\fake-cloud.cmd`), not with a live OneDrive folder. The scan is not an atomic snapshot and its totals may differ from OS-reported usage.

## Desktop packages (GitHub Actions)

Open **Actions → Build desktop packages → Run workflow**. Leave `source_ref` empty to build the selected branch, or specify a tag or commit SHA. The workflow builds five native targets independently:

| Windows | Linux |
| --- | --- |
| x86_64 (baseline) | x86_64 (baseline) |
| x86_64-v3 | x86_64-v3 |
| | aarch64 |

Download the resulting archives from the workflow run. They are not automatically published as releases. Each job reports the archive's SHA-256 and source commit. CI uses Blood 0.0.28; the manual instructions below retain the previously tested 0.0.26 setup. Linux packages target Ubuntu 24.04 and bundle wgpu-native, but still require system graphics libraries and drivers. Initial CI validation is pending.

## Build and run

The repository contains source code; CI archives are available after successful workflow runs. Install **Blood v0.0.26** from its [official release](https://github.com/anomalyco/blood/releases/tag/v0.0.26) and add it to PATH. Windows requires Visual Studio C++ build tools and a Windows SDK.

From PowerShell in the project directory:

```powershell
.\build-and-run.cmd
```

The script discovers the MSVC x64 developer environment, resolves dependencies and builds the application before launching. No change to PowerShell execution policy or compiler confinement is required. If compilation fails, the script does not launch an old executable. Build from an NTFS drive: Blood 0.0.26 cannot link on FAT32 or exFAT, which most flash drives use.

### Linux

With Blood and the native UI dependencies installed system-wide, run from the project directory:

```bash
sh build-and-run.sh
```

The script puts the program into `~/.local/bin/BloodCell` and does not start it if the build fails. To add BloodCell with its icon to the applications menu, run `sh add-to-menu.sh`; `sh add-to-menu.sh --remove` takes it out again.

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
