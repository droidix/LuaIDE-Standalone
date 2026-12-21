# LuaIDE dependency analysis

The baseline is [O3DE 3a8c16637ba348e570bcb53b113a2a0a16232ed4](https://github.com/o3de/o3de/tree/3a8c16637ba348e570bcb53b113a2a0a16232ed4). The Git tree has 31,285 entries and 312,692,971 bytes of blobs including LFS pointers. The original checkout is shallow with pointer files. The standalone tree contains the actual resource bytes.

## Target graph

Solid arrows represent build requirements. The dotted edge represents a running connection.

```mermaid
flowchart TD
    IDE[LuaIDE.app] --> App[LuaIDEApp objects]
    App --> Tools[AzToolsFramework subset]
    Tools --> Widgets[AzQtComponents]
    Widgets --> Qt[Qt6 Widgets Gui Core SvgWidgets Svg Xml]
    Widgets --> AF[AzFramework subset]
    Tools --> Remote[RemoteTools static component]
    Runner[One LuaIDERunner per Lua version] --> Remote
    Runner --> Scripts[AzCore script sources for that version]
    App --> Scripts55[AzCore script sources for Lua 5.5]
    Scripts --> Lua[Matching Lua library]
    Scripts55 --> Lua55[Lua 5.5.1]
    Scripts --> Core
    Scripts55 --> Core
    Remote --> AF
    AF --> Net[AzNetworking]
    Net --> Core[AzCore and AZStd]
    Core --> Deps[mimalloc, CityHash, RapidXML and RapidJSON]
    Core --> Apple[macOS SDK, AppKit and Foundation]
    Net --> Gen[AzAutoGen.py, Jinja2, XML and templates]
    Remote --> Gen
    App -. Loopback TCP 6777 .-> Runner
```

The generator produces source for AzNetworking and RemoteTools. Five AzCore script sources compile against each version's Lua headers. The GUI and the default runner share the Lua 5.5 build of those files. The bundle target copies all five runners into the app as sibling executables. Each runner links a single interpreter and runs independently of Qt. The test driver links the same LuaIDEApp objects with QtTest. A test-only C module built for each version resolves its Lua symbols from the matching runner at load time.

## Original build edges and decisions

The upstream [LuaIDE CMake entry](https://github.com/o3de/o3de/blob/3a8c16637ba348e570bcb53b113a2a0a16232ed4/Code/Tools/LuaIDE/CMakeLists.txt) declares six dependencies and a LuaTools Gem variant. `ly_add_dependencies(Editor LuaIDE)` makes Editor depend on LuaIDE. Nothing there requires starting Editor.

| Edge | Standalone decision and evidence |
| --- | --- |
| Legacy::CryCommon | The one platform include in LUAEditorContextInterface.h contributed no required definitions after including AzCore platform headers. No CryCommon input appears in the build. |
| AZ::AzCore | Retain the foundational source lists and Mac platform list. Includes AZStd, allocator implementations, component application, EBus, jobs, diagnostics, reflection, serialization, settings, IO, ScriptContext and Lua debugging. Exclude unused compressed streams. |
| AZ::AzFramework | Five translation units supply LocalFileIO, the Unix-like implementation, script agent bus, reflection and remote debug agent. Retain associated interfaces, traits and header-only helpers. |
| AZ::AzNetworking | Retain the transport, packet, connection, serializer and framework machinery. Both endpoints use plain TCP on IPv4 loopback. The Mac build uses the upstream no-OpenSSL branch. |
| AZ::AzQtComponents | Keep the library, Mac platform code, styles, icons, fonts and controls. Exclude demos, gallery and tests. Two style files referenced by resources.qrc live in Code/Editor/Style. |
| AZ::AzToolsFramework | Use legacy application, IPC and UI, UICore, logging, target selector and reflected preference editor. Limit property registration to the handlers actually used. Exclude the entity inspector, document property editor bridge and asset browser. |
| LuaTools Gem variant | Only RemoteTools contributes a required service. Its system component and join thread link statically. The GUI registers the agent descriptor for message reflection. Only the debug runner activates the agent. |
| Optional tools | Omit ToolsCrashHandler, Project Manager, Asset Processor, asset catalog/database, Perforce, Gem discovery, engine Python bootstrap and external project registration. Filesystem paths, LocalFileIO and QFileSystemModel cover document access. |

No rendering, physics, game simulation, animation, audio or terrain implementation is linked. Some foundational libraries contain generic math, asset types or interfaces named after engine features. Removing them would break the retained manifests, serialization or type declarations.

## File and linker evidence

[dependency-files.tsv](dependency-files.tsv) records the original Apple Silicon Release inventory with one runner. Regenerate the inventory below to include the four additional runners and their script libraries. The table counts each runner separately and includes the five script sources in AzCore. An object in a map can still have individual functions removed by dead stripping.

| Group | Imported paths | Directly compiled imported files | IDE archive members | Runner archive members |
| --- | ---: | ---: | ---: | ---: |
| AzCore including AZStd | 1,220 | 292 | 257 | 255 |
| AzFramework | 38 | 5 | 5 | 3 |
| AzNetworking | 154 | 40 | 33 | 33 |
| AzQtComponents | 666 | 117 | 110 | 0 |
| AzToolsFramework | 163 | 28 | 28 | 0 |
| RemoteTools | 5 | 2 | 3 | 3 |
| LuaIDE | 73 | 25 | direct objects | 0 |
| Code/3rdParty | 20 | 1 | 1 CityHash | 1 CityHash |
| Code/Editor styles | 2 | 0 | embedded | 0 |
| Licenses and AzAutoGen | 4 | 0 | 0 | 0 |

The GUI and default runner each link one Lua 5.5 `onelua` object. The other runners link the Lua release's individual C objects, 29 for Lua 5.1 and 32 each for 5.2 through 5.4. Each executable links 31 mimalloc members. RapidXML and RapidJSON are headers. Of the 2,345 imported paths, 510 compile directly, 1,022 are included, 483 supply resources, 16 feed Qt generators, 8 feed packet generation, 13 are build manifests, 16 are attribution, 136 relate to other platforms or tooling, and 141 were unobserved. The latter include many public AzCore headers. See [dependency reduction](dependency-reduction.md) for the criteria used to retain these.

For the full per-translation-unit dependency lists run the following in the [build environment](building.md).

```sh
cmake --preset release -DLUAIDE_LINK_MAPS=ON
cmake --build --preset release
python3 scripts/dependency_report.py build
```

This reads `compile_commands.json`, `ninja -t deps`, all six Apple linker maps and the Qt resource manifests. It writes `build/compiler-inputs.json` and `build/dependency-files.tsv`. The index uses `$build/` for generated files and extracted third-party packages. It checks for unexpected compiler inputs outside the source, build and Apple SDK/toolchain paths. Pass `--report docs/dependency-files.tsv` to refresh the tracked inventory.

## Platform and generated inputs

* The selected Mac source lists use Apple, UnixLike, UnixLikeDefault, Clang and common fallback implementations for file access, process paths, threads, sockets, IPC, atomics, allocator support and diagnostics. The Mac LuaIDE platform manifest is empty. Windows and Linux files retained in the tree do not constitute tested ports.
* [Packets.cmake](../cmake/Packets.cmake) drives the retained AzAutoGen.py on CorePackets.AutoPackets.xml and RemoteTools.AutoPackets.xml. Five Jinja templates emit AutoPackets headers, inlines and implementation units, plus the RemoteTools dispatcher header and inline. Outputs live under `build/generated`. The Lua 5.5 public headers go into `build/include/Lua`. The other versions have separate include directories such as `build/lua51/include/Lua`.
* CMake AUTOMOC, AUTOUIC and AUTORCC produce QObject metadata, forms and embedded resources. Alongside the four upstream Qt resource collections, the editor embeds the standard library names collected by [standard-library.lua](../scripts/standard-library.lua) with each runner. The app icon comes from hex_lua.ico.
* [Dependencies.cmake](../cmake/Dependencies.cmake) pins Qt 6.12.0 rev3, Lua 5.1.5 through 5.5.1, RapidJSON and mimalloc. Lua 5.5 retains MAKE_LIB and the macOS platform defines. The earlier versions use POSIX and dlopen for native module loading. See [third-party notices](../THIRD_PARTY_NOTICES.md).

## Runtime requirements

The IDE needs a Qt platform plugin, styles, SVG/icon and GIF loaders and a writable user settings directory. The package includes the Cocoa and offscreen platforms, Mac style, SVG and GIF image loaders, SVG icon engine and the six Qt frameworks in the graph. The GUI uses legacy application and system entities, jobs, reflection, serialized user preferences and a Qt-driven AZ tick. Debugging adds RemoteTools, loopback TCP, agent message reflection and a target ScriptContext. The ordinary runner launches without starting network services. The [application architecture](architecture.md) and [debugger flow](debugger-architecture.md) explain registration and lifetime.
