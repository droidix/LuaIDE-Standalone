# LuaIDE dependency analysis

The extraction baseline is O3DE `3a8c16637ba348e570bcb53b113a2a0a16232ed4`. The Git tree has 31,285 entries and 312,692,971 bytes of blobs including LFS pointers. The original working tree is a shallow, unsmudged checkout. The resource import verifies the SHA-256 of each restored LFS object.

## Target and service graph

```mermaid
flowchart TD
 IDE[LuaIDE] --> Legacy[AzToolsFramework UI/LegacyFramework, Logging, UICore]
 IDE --> UI[AzQtComponents]
 Legacy --> UI
 UI --> Qt[Qt 6 Widgets, Gui, Core, SvgWidgets, Svg, Xml]
 IDE --> Local[AzToolsFramework LocalFileSCComponent]
 IDE --> File[AzFramework LocalFileIO]
 IDE --> Debug[LUADebuggerComponent]
 Debug --> Protocol[AzFramework ScriptDebugMsgReflection, IRemoteTools]
 Runner[LuaIDERunner] --> Agent[AzFramework ScriptRemoteDebugging]
 Agent --> Protocol
 Agent --> SC[AzCore ScriptContext and ScriptContextDebug]
 Protocol --> Remote[RemoteTools system component]
 Remote --> Network[AzNetworking]
 Network --> SSL[OpenSSL]
 Network --> Core[AzCore including AZStd]
 SC --> Core
 File --> Core
 Local --> Core
 Core --> Lib[Lua, RapidXML, RapidJSON, cityhash, mimalloc, zstd, zlib]
```

Arrows include runtime service use. The two processes have separate AZ environments and communicate by TCP. The original `Code/Tools/LuaIDE/CMakeLists.txt` attaches the LuaTools Gem variant at runtime. The Editor dependency points **from** Editor to LuaIDE. The IDE does not launch or link Editor. The optional external crash handler is unrelated to debugging scripts.

## Source boundaries

* `Source/Editor/LuaEditor.cpp` installs LocalFileIO and DPI settings. LuaIDEApplication extends StandaloneToolsApplication and the legacy EditorFrameworkApplication, which uses ComponentApplication, its system entity, an application entity and an edit context. UIFramework drives Qt and tick delivery. Preserve AZ allocation, jobs, settings providers, EBus, descriptors and XML reflection. The engine launcher, registered projects, Editor modules and asset pipeline are unnecessary for ordinary files.
* `lua_ide_files.cmake` lists the context, views, syntax highlighter, block state, breakpoint and folding gutters, completion model, UI forms, preferences, find/replace, recent files, dock panels and debugger. The window currently requests an asset database, an AssetBrowser tree and a product path picker. The context requires AssetProcessorToolsConnection, waits for the processor and maps source and product names. Replace these edges with a filesystem model and actual source paths. Keep the source-control bus and its upstream local provider. The header-only CryCommon dependency in LUAEditorContextInterface warrants checking against actual compiler use.
* The UI needs moc for QObject classes (including .hxx), uic for forms and rcc for LegacyFramework/Resources/sharedResources.qrc and the two AzQtComponents resource collections. Icons, styles and fonts are runtime inputs even when absent from compiler dependency files. Qt needs a platform plugin, image/icon loaders and platform styles.
* AzCore uses its azcore_files and azstd_files manifests plus platform lists. Mac selects Apple, UnixLike, Clang and default implementations for allocation, threads, socket I/O, process paths, IPC, dynamic libraries and diagnostics. Retain foundational libraries together to protect reflection and registration. AzFramework supplies LocalFileIO, string helpers, script protocol and agent. No rendering, game framework, physics, audio, animation or terrain targets are needed.
* The GUI talks through debugger buses to LUADebuggerComponent. BreakpointPanel, StackPanel, WatchesPanel and the editor context consume responses. On the target, ScriptRemoteDebugging uses the ScriptDebugAgent bus, ScriptContext and the Lua hook implementation. The shared key is LuaRemoteTools (default port 6777). RemoteTools targets loopback as a client. Check the actual listener bind separately. Verify compression configuration at both ends. Keep the protocol reflection even where there are no obvious linker references.
* AzNetworking CorePackets and the RemoteTools connection/message packets are generated from AutoPackets XML and Jinja via cmake/AzAutoGen.py. The Gem additionally needs dispatcher generation. Ordinary CMake targets can use these generators and upstream source lists without engine discovery, Python bootstrap, Gem scanning, asset builds or Editor packaging.
* Upstream pins Lua 5.5.1 in Code/3rdParty/lua. On macOS the mobile guards in lua.patch test whether TARGET_OS_IPHONE is defined, which also affects desktop standard libraries. Use the matching desktop Lua sources with the original MAKE_LIB build. Mac arm64 Qt 6.12.0 and OpenSSL 4.1.1 are prebuilt third-party archives listed in BuiltInPackages_mac_arm64.cmake.
