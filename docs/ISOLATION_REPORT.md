# Isolation report

| Surface | Recovered Mercator setting | Evidence and limits |
| --- | --- | --- |
| Source and CMake output | Independent checkout and its `build-engine` directory | `CMAKE_HOME_DIRECTORY` targets the recovered checkout. The backup cache targets Victoria II and must not be rebuilt. |
| Executables and windows | `Mercator.exe`, `launch_mercator.exe`, `dbg_mercator.exe` | Windows launch and crash dispatch use executable siblings. The launcher title was observed. The game window title is confirmed by source. Linux title was corrected in source. |
| Settings and documents | Windows LocalAppData and Documents under `Project Mercator` | `src/filesystem/simple_fs_win.cpp` implements these roots and the `MERCATOR_DATA_DIR` override. Saves, scenarios, templates, OOS and data dumps are separate. |
| Linux writable data | `~/.local/share/ProjectMercator` | Source inspection only. |
| Music and crash artifacts | `TEMP/Project Mercator music` and Documents `Project Mercator/crash dumps` | Music respects the OS temp root. Debugger dump output has its own default and was not triggered. |
| Network and deployment | Mercator-specific port, logs, executable identities and Compose configuration | Source evidence only. No host, server, installer, connector or container was run. |
| Runtime smoke | Workspace copies of the binaries, distinct cwd, data directory and temp directory | Direct launch reached the real Mercator launcher. No game scenario or server was started in this check. |

Six selected protected original files were fingerprinted around smoke testing. The check is scoped evidence rather than a full file-access trace. AppData access was denied in the default shell. Installer and connector update behavior, Roaming AppData, OS and GPU caches, Linux runtime and network isolation require their own runtime verification. Historical attribution and game asset compatibility references remain in the source.

The staged launcher closed after the smoke test. A separate single-player scenario process was subsequently started. Computer Use was stopped by the user before its renderer could be verified. The six sampled original hashes matched before and after the observed launcher smoke, and the original Documents data aggregate remained 108 files and 2,077,177,264 bytes.
