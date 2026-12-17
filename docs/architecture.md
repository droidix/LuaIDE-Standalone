# Application architecture

LuaIDE is the original Qt desktop application under [Code/Tools/LuaIDE](../Code/Tools/LuaIDE). The executable and GUI tests share the same main function, application classes, editor, dialogs and docks. [standalone](../standalone) contains the process controller, document path helper and runner. The only required Gem is the statically linked RemoteTools implementation.

## Startup and shutdown

1. [LuaEditor.cpp](../Code/Tools/LuaIDE/Source/Editor/LuaEditor.cpp) creates the AZ trace object and LocalFileIO singleton, selects the upstream high-DPI policy and hands the process arguments to `LUAEditor::Application`. The application description disables the project manager, asset processor and Perforce.
2. `LegacyFramework::Application` derives from `AZ::ComponentApplication`. It handles the shared memory instance check, creates the system entity and edit context, and restores the application entity from user storage. Descriptors are registered before the entities initialize. AZ allocation, object streams and the EBus implementation come from the retained AzCore sources.
3. [StandaloneToolsApplication.cpp](../Code/Tools/LuaIDE/Source/StandaloneToolsApplication.cpp) registers networking, RemoteTools, IPC, jobs and user settings. The system entity hosts the UI framework and network services. The application entity supplies the job manager for local file operations, IPC and missing settings providers.
4. [LuaIDEApplication.cpp](../Code/Tools/LuaIDE/Source/LuaIDEApplication.cpp) adds the document context, debugger component, local source-control provider and property manager. Registration of the script agent descriptor supplies message reflection to the GUI serializer. Only a debugging runner activates the agent.
5. [UIFramework.cpp](../Code/Framework/AzToolsFramework/AzToolsFramework/UI/LegacyFramework/UIFramework.cpp) runs QApplication. A queued bootstrap restores contexts and a Qt ticker dispatches queued system events and OnSystemTick. This services jobs, RemoteTools and editor callbacks. The UI asks contexts for shutdown permission, saves local state, deactivates components and stops the listener. Closing the window also cleans up the owned child process.

When a second instance receives a file argument it forwards the absolute path through the original shared-memory IPC component. The IPC listener uses the application name captured during activation. This keeps FrameworkApplicationMessages on the UI thread. The worker queues received commands for the next system tick through IPCCommandBus. It joins before its shared memory is released.

The binaries carry the AZ profile definitions even for an optimized CMake Release build. Defining the engine's `_RELEASE` macro would compile out RemoteTools. The application has no engine registration, Gem loading step, asset catalog, engine install or project file prerequisite. AzCore retains general registry and path-discovery code. The [isolated verification](testing.md) runs with a temporary home and read access to both original trees denied.

## Editor and settings

* [LUAEditorContext.cpp](../Code/Tools/LuaIDE/Source/LUA/LUAEditorContext.cpp) owns document records, source bytes, breakpoints, recent state and EBus handlers. The inherited `m_assetId` and `m_assetName` fields identify local paths. [DocumentPath.h](../standalone/DocumentPath.h) resolves physical names, including macOS directory aliases, before the debugger compares them.
* [LUAEditorMainWindow.cpp](../Code/Tools/LuaIDE/Source/LUA/LUAEditorMainWindow.cpp) manages the existing docked views, menus, shortcuts and debug state. A QFileSystemModel populates the Lua Files panel with directories and Lua files. Open Folder, folder drops and folder arguments select the same root for that model and the run settings. The local file provider supplies writable and read-only status. Historical Perforce identifiers remain in some callbacks and traces.
* `LUAViewWidget` hosts the upstream `LUAEditorPlainTextEdit`, syntax highlighter, block state, folding widget, breakpoint gutter and completion machinery. A short-lived state from the linked Lua library enumerates standard functions for the completion list. The script itself runs only in the child. File loads and saves use AZ file APIs and UTF-8 text.
* The original reflected property editor uses AZ serialization and edit metadata. Its standalone selection registers the integer, string, color and checkbox handlers used by LuaIDE. The property manager and UI controls remain in AzToolsFramework and AzQtComponents.
* User files live under `QStandardPaths::GenericDataLocation/LuaIDE`, normally `~/Library/Application Support/LuaIDE` on macOS. AZ user settings include the app-local and global XML providers. The Qt settings use INI format under the O3DE organization and LuaIDE application name. Run settings are keyed by the selected folder. Automated tests isolate both stores under a temporary home.

## Script launch

[RunController.cpp](../standalone/RunController.cpp) adds actions, a settings dialog and a Script Output dock to the existing main window. An explicit entry takes precedence over the active document. Relative entry and working-directory settings use the folder root. An empty working directory uses the entry file's parent. The main window synchronizes and saves a modified entry before launch. Save dependent modules explicitly.

QProcess launches the sibling LuaIDERunner directly. Arguments are passed as a list, decoded stdout and stderr are shown in the dock, and stdin is closed through the null device. The display retains at most 5,000 blocks and about 512 Ki characters. Stop sends terminate followed by kill after one second if necessary. Restart waits for the process to finish and for any previous RemoteTools endpoint to disconnect.

[Runner.cpp](../standalone/Runner.cpp) opens Lua 5.5.1 with its desktop standard libraries. A caller-owned Lua state allows ordinary globals when passed to AZ::ScriptContext. The runner restores `package.loadlib` after context initialization, adds entry-relative module paths, fills `arg` and passes varargs. It loads the selected file and calls it through a protected Lua call with a traceback handler. The ScriptContext expires before the Lua state closes. Debug mode adds the separate [O3DE agent lifecycle](debugger-architecture.md).

The process boundary keeps a script error or crash from bringing down the UI. Scripts and native modules still have the user's privileges. Run trusted code only.
