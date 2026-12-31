# BloodCell access policy

Version 0.0.1 uses constant data. The Wasm module has no imports. The page does not request file access, persist state, or transmit data. Browser operations and the build tools' output files are outside the scope of this guarantee.

## Mandatory restrictions for the future scanner

- ReadOnlyFs provides only enumeration and metadata. Never read user file contents or download cloud files. Never request permission to write, delete, rename, or change permissions or attributes. No cleanup commands, telemetry, settings persistence, logs, registry writes, or exports.
- The sole exception to the write prohibition is optional, disableable autosaving of completed snapshots. Only SnapshotStore may create its own directories and new snapshots under LocalAppData/BloodCell/snapshots on Windows. Do not accept arbitrary paths. Never overwrite existing files. If the destination cannot be verified, continue without writing.
- Bind operations to verified directory handles. Reject redirections, links, and path substitutions. Checking a textual path prefix is insufficient. Exclude the snapshot store from scanning. Paths stored in snapshots are confidential.
- The scanner and interface must not receive write capabilities. Before release, verify operating system restrictions and trace operations, including unprivileged execution, write-protected media, cancellation, path substitution, and disabled autosaving. No flag may expand permissions. Do not claim that isolation has been implemented before verification.

## Version 0.0.2

The native UI uses synthetic data. The package grants only Env to inspect arguments (not Fs, Net, or Process). It uses FFI exclusively through the standard UI graphics library. The application rejects all arguments before opening a window. In particular, the standard `--headless-render` option is unavailable through BloodCell. Do not add experimental write flags to released code.

The Blood manifest does not confine native libraries or drivers. Do not claim an operating-system guarantee until tracing and isolation have been verified. Snapshots are not implemented; the application must not independently persist settings, caches, or logs.

## Version 0.0.3

Layout, navigation, and window geometry control have changed through the standard WindowHost. No permissions, file operations, or launch arguments have been added. Dimensions are held only in memory.

## Version 0.0.4

Programmatic window geometry control has been removed; standard initial and minimum dimensions are set when opening the window. All other capabilities and restrictions remain unchanged.

## Version 0.1.0

The manifest still does not grant Fs, Net, or Process. A dedicated ReadOnlyHost FFI service adds eight named operations: discovery, start by volume index, traversal step, cancellation, memory release, state fields, node fields, and copying a name into a memory buffer. Its external interface neither accepts a path nor returns handles. UI handlers do not receive this service: only the top-level loop calls it, while rendering uses prepared data. All launch arguments are rejected.

Windows NTFS: the root handle is opened with FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES | SYNCHRONIZE and OPEN_EXISTING, without write access or access to ordinary file contents. A child directory is opened relative to its already-open parent using NtCreateFile/FILE_OPEN, FILE_DIRECTORY_FILE, and FILE_OPEN_REPARSE_POINT. After opening, the identifier, volume, and attributes are checked. Directory entries with reparse/offline/recall attributes are skipped. Network and optical volumes are excluded. Linux: O_RDONLY | O_DIRECTORY | O_NOFOLLOW, fstatat(AT_SYMLINK_NOFOLLOW), openat, and verification of the device, inode, and mount ID (reject if mount ID is unavailable). Other POSIX systems have not been tested. Ordinary file metadata can be obtained without opening file contents. The scanner makes no write calls. A separate arbitrary-directory entry point is available only under BC_TEST and is excluded from the manifest.

This is not protection against arbitrary machine code or a promise that no storage changes can occur: the OS may update its own metadata, the window host/driver remains in the same process, and absolute operating-system restrictions have not yet been verified. Windows system-call tracing is still required. Autosaving is absent. There is no write permission even in AppData.

## Version 0.1.1

The eight ReadOnlyHost operations are unchanged. The traversal step accepts a time limit in microseconds; starting a scan queries volume capacity again. The only addition is reading monotonic clocks (clock_gettime, QueryPerformanceCounter). No new opens, access rights, or write calls exist.

## Version 0.1.2

Rendering, sector calculations, and the frequency of time checks have changed. ReadOnlyHost operations, permissions, and disk access remain unchanged.

## Version 0.2.0a1

Traversal has moved to one worker thread within the same process; this is not isolation or a separate set of permissions. ReadOnlyHost still has eight operations; `bc_step` has been replaced with `bc_poll`, which takes no arguments. Permissions, open flags, and directory checks are unchanged. Only thread creation and joining, delays, and signal masks have been added.

The interface calls all operations from one thread. While the worker is running, `bc_node` and `bc_name` return an empty response for its volume; only atomic counters are available. The tree becomes visible after the worker has been joined. If a system call hangs during shutdown, memory is intentionally not freed; the OS will reclaim it.

## Version 0.2.0a2

ReadOnlyHost now has ten operations: `bc_child` (child of a directory by index) and `bc_volume` (volume name) have been added. Both only read memory. The external interface still accepts no paths.

Linux: the volume list is obtained by reading `/proc/self/mountinfo` with O_RDONLY | O_CLOEXEC. This is a kernel table, not a user file; it remains the only file read. Only local filesystems from a fixed allowlist are included in the list. At scan start, the mount ID of the opened directory is checked against the table.

Windows: ordinary files, including cloud files, are still not opened; their sizes are taken from directory entries. A cloud directory is opened only if it has neither RECALL nor OFFLINE flags; otherwise it is skipped under the “cloud folders” category. The worker asks the system not to hide placeholder flags (`RtlSetThreadPlaceholderCompatibilityMode`); this is a thread setting and does not affect the disk. On Windows this was confirmed with a simulated cloud client (0.2.0a5): it received no requests during scanning. Actual OneDrive behavior has not been tested.

## Version 0.2.0a3

ReadOnlyHost has eleven operations: `bc_volumes` has been added to return sets of volumes from memory. `bc_discover` now only starts discovery and returns immediately; it may be called again using the Refresh button, but not during a scan.

A separate short-lived thread queries each volume's capacity. On Linux this is `statvfs` on a path from the mount table; on Windows it is `GetDriveTypeW`, `GetVolumeInformationW` (the serial number identifies volume replacement), and `GetDiskFreeSpaceExW`. The thread does not open files or directories. `SetThreadErrorMode` suppresses the system dialog for an empty drive only for that thread. If a disk hangs, the thread continues waiting and the OS terminates it when the application exits.

The `needs { ReadOnlyHost }` effect limits which operations Blood code can call. The Blood compiler cannot inspect the C code beyond this boundary or the decisions of other processes, such as OneDrive. Therefore, the effect cannot prove that downloads will not occur. This restriction relies on the scanner not opening files or directories with RECALL and OFFLINE flags.

## Version 0.2.0a4

The application's operations, permissions, and disk access are unchanged. The Windows arbitrary-directory entry point is compiled only with BC_TEST, as on Linux, and is not included in the manifest.

`tests/fake_cloud.c` is a separate test program; it is not included in BloodCell. Unlike the scanner, it writes: it creates and removes its own folder in TEMP and temporarily registers it as a cloud folder. Cleanup in this version was unsafe: it deleted files by name, including files in a folder that existed before the test started.

## Version 0.2.0a5

The application has not changed; cleanup in `tests/fake_cloud.c` has been fixed. A fresh directory is created for each run: `CreateDirectoryW` fails if the name is already occupied, including by a link. The file identifier on the volume is recorded for every created object. During cleanup, each object itself is opened without following its reparse point, its identifier is checked, and deletion uses the same handle. Any object whose identifier does not match is left in place; directories are removed only if empty. Cloud files are themselves reparse points, so simply checking for the absence of reparse points would be incorrect. The temporary executable is placed in its own new directory.

If the test is forcibly interrupted, its directory and registration may remain. Subsequent runs do not touch them.

## Version 0.2.0

Application operations, permissions, and disk access have not changed. The Blood compiler embeds the Windows icon into the executable using the manifest's `windows.icon` field; no separate icon file is needed at runtime. `add-to-menu.sh` is a separate script that the user runs explicitly: it writes two files (a shortcut and an icon) in the home directory without replacing or removing unrelated files with the same names.

## Preparation of the first public commit

The chart no longer reacts to mouse-wheel rotation. Permissions and FFI are unchanged, and the restrictions of version 0.1.0 remain in force. The user's verification of the previous build on Windows does not replace system-call tracing or prove complete isolation.
