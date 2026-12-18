# Standalone LuaIDE extraction report

The standalone repository contains the original O3DE LuaIDE, the selected AZ frameworks, RemoteTools and an independent Lua execution target. The source is pinned to [O3DE 3a8c16637ba348e570bcb53b113a2a0a16232ed4](upstream-provenance.md). The first working standalone application was committed as `d177871`, the runner as `afd876c` and the integrated debugger as `019861a`. The measurements below describe the source at `7744715` and the release binaries built at `06b6ae3`. See [dependency reduction](dependency-reduction.md) for subsequent changes.

## Source measurements

| Measure | Result |
| --- | ---: |
| Upstream Git tree | 31,285 entries, 312,692,971 bytes (298.21 MiB) |
| Standalone Git tree | 2,406 files, 21,082,342 bytes (20.11 MiB) |
| Imported paths, including resources and notices | 2,352 |
| Imported code files, including build inputs and UI forms | 1,835 |
| Imported C, C++, Objective-C++ and header files | 1,796 |
| Imported code lines at the pinned revision | 417,650 |
| Original code lines still present after adaptations | 416,578 |
| Original native source lines before and after subtractions | 410,896 and 409,856 |
| Upstream files modified locally | 45 |
| Upstream files with original content | 2,307 |
| Added files, including documentation and inventories | 54 |
| Added lines in imported code | 686 |
| Code lines in new files | 2,769 |
| Total newly written code lines | 3,455 |

The standalone Git tree is about **93.3% smaller** by uncompressed blob bytes. These totals exclude Git history, build outputs, downloaded dependencies and ignored files. The upstream tree contains LFS pointers. The standalone tree includes the actual bytes for 137 LFS-backed paths. On this machine `du -sk` measured 435,428 KiB for the original shallow checkout including its .git directory and 386,264 KiB excluding .git. Disk allocation and packed history vary independently of source size.

The physical line count includes blank lines and comments. [report.py](../scripts/report.py) reads original Git blobs, verifies hashes and uses Git's line diff for modified code. Its native group covers C-family implementations, headers and inlines. The wider count includes CMake, Python, Lua, Jinja and Qt .ui forms. Of the 2,769 lines in new files, 704 implement standalone application logic, 262 configure the build, 611 support packaging and maintenance, 1,132 are tests and 60 are examples. The 686 added lines in existing code include 664 native lines. Generated sources, prose and inventories are excluded from the code counts.

## Release measurements

| Item | Development build, bytes | Packaged, bytes |
| --- | ---: | ---: |
| LuaIDE | 33,496,888 | 27,306,400 |
| LuaIDERunner | 19,698,336 | 11,872,960 |
| App bundle payload | | 63,510,457 |
| Distribution ZIP | | 20,064,834 |

The measured file is `dist/LuaIDE-1.0.0-macOS-arm64.zip`. Its SHA-256 is `6c023f064ccf40e7e838088160c7c65a65a31756d0dbf1bd1f6fff0a065a218a`. The payload is the sum of the uncompressed ZIP entries under LuaIDE.app. The archive also contains the examples and getting-started guide. Repackaging changes timestamps and can change checksums and sizes.

The desktop app dynamically loads QtCore, QtGui, QtWidgets, QtSvg, QtSvgWidgets and QtXml plus macOS system libraries. The bundle includes Cocoa, offscreen, Mac style, GIF, SVG and SVG icon plugins. The runner's direct dynamic dependencies are AppKit, Foundation, libc++, libSystem and libobjc. It has no Qt or O3DE dynamic library requirement. The packaging checks use otool, codesign and lsof.

## Scope and verification

* Retained AzCore and AZStd including ScriptContext and ScriptContextDebug, AzNetworking, AzQtComponents, selected AzFramework and AzToolsFramework components and the RemoteTools Gem. [Dependency analysis](dependency-analysis.md) covers 561 compilation records, 2,478 distinct compiler inputs from the project, build and packages, both link maps and Qt resources.
* External packages are Qt 6.12.0 rev3, Lua 5.5.1, mimalloc 3.7.2 and the pinned RapidJSON revision. CityHash and RapidXML are vendored. See [building](building.md) for versions, tool pins and hashes and [notices](../THIRD_PARTY_NOTICES.md) for attribution.
* Excluded engine Editor code, CryCommon, rendering, physics, audio, animation, terrain, game simulation, game launchers, the asset pipeline, Perforce, unrelated Gems and engine projects. [Post-debugger reductions](dependency-reduction.md) removed 66 additional imports and the standalone OpenSSL, zlib and zstd dependencies.
* Verified macOS 27.2.1 on Apple Silicon with Xcode 27.2, Apple Clang 21, Ninja and Unix Makefiles. The ten [tests](testing.md) cover real document edits, a separate Lua process, native module loading, the debug transport, breakpoints, stepping, stack and value inspection, script errors, detach, stop and restart. The release test also launches the actual packaged app without test flags and connects the packaged runner twice.
* The [clean export procedure](testing.md) denies access to the engine and original workspace and checks the resulting build metadata. The original O3DE checkout remains in place. The IDE needs no external registration, game or supporting engine process.
* [Limitations](known-limitations.md) include the single platform, ad-hoc signing, one local target, noninteractive GUI stdin, bounded inspection and unverified external O3DE interoperability. Native dialogs, hardware shortcuts and multi-monitor layout have a manual checklist.

## Reproduce the measurements

From the repository root after building and packaging, with a separate upstream Git repository available for historical comparisons, run

```sh
python3 scripts/upstream.py --check
python3 scripts/report.py ../o3de --build build --package dist/LuaIDE-1.0.0-macOS-arm64.zip
git ls-tree -r -l HEAD | awk '{bytes += $4} END {print NR, bytes}'
```

The [import inventory](upstream-files.tsv), [modified files](modified-upstream.tsv) and [standalone files](standalone-files.txt) together define the source snapshot. Only the historical comparison command requires upstream objects.
