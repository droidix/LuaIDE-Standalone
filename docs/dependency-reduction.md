# Dependency reduction

## Initial extraction

The first compiling tree kept AzCore and AZStd, AzNetworking and AzQtComponents together. The first build used 2,418 imported paths. Only a subset of AzFramework and AzToolsFramework and the RemoteTools component were copied. The editor, rendering and physics stacks, game simulation, audio, animation, terrain, game and project launchers, the asset pipeline, Gem scanning, Perforce and engine test runners were already outside this graph. Two Qt style resources live under Code/Editor. No Editor object code is built.

The working debugger baseline is Git commit `019861a`. This is the reference for the following reductions.

## Unused services and duplicate imports

With a Release Ninja build, collect compiler inputs via `ninja -C build -t deps` and enable Apple link maps with `-DLUAIDE_LINK_MAPS=ON`. Review the Qt resource XML, reflection callbacks, system entity, job API and original source manifests before treating any unobserved input as removable.

* Removed 48 imported files totaling 2,303,598 bytes. These include unbuilt AzCore test helpers, the filtered asset database listener, the engine-only LuaIDE CMake entry, unused log variants and data models, an unused IconButton, unreferenced icons and styles, and a second Open Sans collection. All ten fonts and their license were byte-identical to the retained AzQtComponents collection in resources.qrc. TracePrintFLogPanel, the property editor, all active Qt resource collections and the original UI forms remain.
* Removed explicit application creation of the asset manager and streamer and the Registry/streamer.setreg copy. This stage retained the job manager for the local file provider. AzCoreModule supplies the task graph, and the duplicate application registration was unnecessary. These components remain available as part of the upstream AzCore library.
* The IDE map went from 35 to 29 AzToolsFramework archive members. Both executable sizes were unchanged after dead stripping. The reduction primarily affects source size, compilation and initialization.
* Reconfigured and rebuilt, removed the stale generated Registry directories from both test and production locations, then ran editor, debugger, execution and runner with Cocoa. All four passed, including an actual breakpoint and a restarted debug target.

## AzNetworking transport dependencies

AzNetworking's default TCP mode is plain TCP and both standalone endpoints are loopback only. The original Mac trait still enabled unused TLS and DTLS support. The initial linker maps contained 900 libcrypto and 87 libssl archive entries per process. Selected the existing `AZ_TRAIT_USE_OPENSSL=0` branch on Mac and guarded the unconditional OpenSSL includes and TLS-only would-block helper. No packet types, serialization formats or TCP operations changed. The new Mac build has no OpenSSL archive or header dependency. The older baseline used O3DE's OpenSSL 4.1.1 rev3 package.

After reconfiguring and rebuilding, the unstripped IDE shrank from 40,074,248 to 33,477,288 bytes and the runner from 30,939,456 to 24,347,744 bytes. Both maps dropped libssl, libcrypto, libzlib and libzstd.
Cocoa editor, debugger, execution and CLI runner tests all passed after this change.

## Compressed file streams

The build still compiled AzCore's optional compressed stream implementation after the networking reduction. The per-unit header index showed only six AzCore translation units used its headers. No archive members for that group appeared in either link map. Filtering those units and their headers out of the upstream list eliminated the standalone zlib and zstd builds and downloads, including zstd's bundled xxHash. Streamer event data and FullFileDecompressor are separate AzCore facilities and remain. This also leaves any private copies in Qt unaffected.

The reduction removed 18 more imports (111,336 bytes). The Ninja compilation database changed from 615 to 560 records. The two executable sizes and linked archive member counts were unchanged. Reconfiguration, the Release build and all four Cocoa/CLI tests passed. See [the file-level evidence](dependency-files.tsv) and `scripts/dependency_report.py` for reproduction.

Subsequent tests added a native Lua module, bringing the test-enabled build to 561 compilation records. The module is built only for testing. The three reduction commits are `d5adb09` (unused files and services), `9303dbc` (transport) and `a13d3b6` (compression).

## Classes Reference dock

LuaIDERunner supplies no O3DE game bindings. The editor no longer requests registered classes, EBuses or globals on attachment. Removing the dock and its filter eliminated four imports and two compilation units, leaving 2,348 imported paths and 559 compilation records. Completion and highlighting use the linked Lua standard library independently of the debugger.

## File permissions

Removing the checkout menu, local provider and source control API eliminated three imports and one compilation unit. LuaIDE now checks local permissions directly with LocalFileIO. The application no longer starts the job manager that served the provider. The current build has 2,345 imported paths and 559 compilation records, including the native menu test added after the Classes Reference removal.

## Retained boundaries

The same audit shows several AzCore and AzQtComponents archive members are built but absent from both maps. Keeping their original platform manifests and related headers together makes upstream synchronization less error prone. Qt moc objects, resource aliases and the AZ module descriptor table can keep less obvious dependencies alive. A missing header observation on arm64 also says little about Windows, x86 vector implementations or Linux. The existing platform source and supporting manifests remain wherever practical. Nothing in the desktop target builds test applications from the engine, its editor or additional Gems.
