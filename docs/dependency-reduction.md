# Dependency reduction

## Initial extraction

The first compiling tree kept AzCore and AZStd, AzNetworking and AzQtComponents together. The first build used 2,418 imported paths. Only a subset of AzFramework and AzToolsFramework and the RemoteTools component were copied. The editor, rendering and physics stacks, game simulation, audio, animation, terrain, game and project launchers, the asset pipeline, Gem scanning, Perforce and engine test runners were already outside this graph. Two Qt style resources live under Code/Editor. No Editor object code is built.

The working debugger baseline is Git commit `019861a`. This is the reference for the following reductions.

## Unused services and duplicate imports

With a Release Ninja build, collect compiler inputs via `ninja -C build -t deps` and enable Apple link maps with `-DLUAIDE_LINK_MAPS=ON`. Review the Qt resource XML, reflection callbacks, system entity, job API and original source manifests before treating any unobserved input as removable.

* Removed 48 imported files totaling 2,303,598 bytes. These include unbuilt AzCore test helpers, the filtered asset database listener, the engine-only LuaIDE CMake entry, unused log variants and data models, an unused IconButton, unreferenced icons and styles, and a second Open Sans collection. All ten fonts and their license were byte-identical to the retained AzQtComponents collection in resources.qrc. TracePrintFLogPanel, the property editor, all active Qt resource collections and the original UI forms remain.
* Removed explicit application creation of the asset manager and streamer and the Registry/streamer.setreg copy. File handling uses LocalFileIO, SystemFile and the local source-control provider. LocalFileSCComponent creates jobs, so the job manager remains. AzCoreModule supplies the task graph, and the duplicate application registration was unnecessary. These components remain available as part of the upstream AzCore library.
* The IDE map went from 35 to 29 AzToolsFramework archive members. Both executable sizes were unchanged after dead stripping. The reduction primarily affects source size, compilation and initialization.
* Reconfigured and rebuilt, removed the stale generated Registry directories from both test and production locations, then ran editor, debugger, execution and runner with Cocoa. All four passed, including an actual breakpoint and a restarted debug target.
