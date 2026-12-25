# Testing LuaIDE

## Automated suite

From the root, use the [build environment](building.md) with `BUILD_TESTING=ON`, the default. Close all other LuaIDE instances. Only one process can listen on localhost port 6777. CTest places a resource lock on the GUI cases. Do not run concurrent suites in separate build trees.

```sh
source .venv/bin/activate
cmake --preset release -DLUAIDE_LINK_MAPS=ON
cmake --build --preset release
ctest --preset release
QT_QPA_PLATFORM=cocoa ctest --preset release
```

The default is Qt offscreen for the GUI tests. The second command using CTest opens native Cocoa windows. [gui.py](../tests/gui.py) gives each mode an isolated home, a working directory and temporary copies of the examples, including a mixed-case file with spaces and parentheses. The tests launch normally with a private temporary directory for the instance lock. The folders, workspace and persistence cases reuse their temporary homes across launches. [GuiTests.cpp](../tests/GuiTests.cpp) runs in a test-only executable that uses the actual LuaIDE entry point and application objects. It drives the windows, Qt controls and editor actions. Debugger responses come from a separate LuaIDERunner process through RemoteTools and AzNetworking. The tests check state in the source view, original dock models and child output.

The editor and debugger tests open and dismiss **Debug** twice, first in an idle editor and later at a breakpoint. On Cocoa, [NativeMenu.mm](../tests/NativeMenu.mm) opens the actual AppKit menu to exercise the native menu delegate. The tests check editor focus, command availability and detaching from the paused script through the menu.

The editor test checks that **View → Show Whitespace** starts off, updates existing and newly opened tabs, and leaves the text and undo history intact. The persistence test checks that the menu and document agree after a restart.

The editor test also opens a read-only script alongside a writable one. It checks that editing and Replace All respect file permissions, that switching back to LuaIDE refreshes them, and that Save As creates an editable copy while preserving the original.

### Executed on Apple Silicon

| CTest | Checked behavior |
| --- | --- |
| editor | Opens a writable Lua file. Checks docks, the View menu, resources, caret color and width, highlighting spans, keyword and standard library suggestions, code folding, breakpoint gutter, Tab and Backtab, undo and redo, find, replace, save and reflected preferences. Exercises a folder argument, folder drop, new file, both search scopes, a zero-width regex and reopening a closed result at its exact position. Holds a main-thread application request across IPC polls and opens a relative path from a second process. |
| close | Presses ⌘W after keyboard input in a writable tab and waits for Qt to destroy the editor. Checks focus returns to the remaining tab, saves changes when closing the last tab, then reopens the file and uses File → Close. The main window must stay open. On macOS the Cocoa test sends ⌘W through AppKit. |
| folders | Launches from `/` with legacy working directories and an explicit project choice. Drives the Qt file dialog to check Home, the last script directory across restarts, command-line files, Recent Files and an explicitly selected project, including `/`. |
| workspace | [WorkspaceTests.cpp](../tests/WorkspaceTests.cpp) checks window placement, title bar alignment and Lua selector visibility across launches and restores a legacy layout with a displaced editor. Covers loose scripts, the folder picker, drops, recent menus, missing folders and retry. Checks that the loose-file and per-folder Lua versions survive restarts and reset independently. Checks that switching releases the old model and run settings, preserves edits, undo and breakpoints, and respects the independent startup and history settings. Simulates a disconnected folder by moving it between launches. |
| versions | Selects a version with the mouse. Checks syntax messages, line navigation, undo and rapid switches with two unsaved buffers. Checks completions and actual script output on all five versions, Restart and Lua 5.1 source links. |
| version_debug | Pauses in each interpreter, watches `_VERSION` and `arg[0]`, inspects locals and steps into, over and out of a function. Changes the selection while paused, edits a numeric local and checks the value and original interpreter in the output. |
| debugger | Runs hello.lua normally. Stops in the original GUI at line 8 and checks completion suggestions while paused. Expands local and watched `user` tables. Steps into `greet` at line 3, checks the script path tooltip and double-clicks the caller's Function cell to navigate to line 8. Steps over to 4, steps out to 9 and continues. Also steps over a call, restarts while paused, detaches and stops a paused child. |
| execution | Checks active-document saving, entry override, quoted arguments, cwd, both streams, loads modules, handles syntax and runtime errors, stops and restarts a running loop and debugs again after disconnection. |
| output | Clicks syntax errors and traceback frames from Run and Debug without LuaLS. Checks required modules, long paths, a relative Unicode filename, hover and drag selection, unsaved edits, nested folds, a split output line, the 5,000-block limit and a file moved after launch. |
| program | Steps across a require-loaded module and back. Checks recursive function names, an anonymous coroutine's definition line and the restored `(main)` frame. Removes breakpoints and inspects a global, nested tables, a watch moving out of scope and coroutine locals. Checks the closure and coroutine results. |
| live | Adds and removes breakpoints in an already running infinite loop, checks the iteration counter changes, detaches and reattaches while running and paused. |
| busy | Occupies port 6777. Checks the IDE reports a bind conflict, the other listener receives no runner connection and ordinary execution still succeeds. |
| inspection | Inspects cyclic and large tables, a 150,000-byte string, an exact integer greater than 2^53 and a throwing watch. Edits a local from 3 to 17 and checks that Lua prints the new value. |
| persistence | Applies, saves and cancels a font change without dirtying the document. Restarts with legacy application components in the saved profile. Checks that the main window opens, retired services drop out of the profile, and the saved font, breakpoint and quoted arguments survive. Hits the restored breakpoint. |
| chunks | Breaks on line 1 of the entry before running any Lua statements. Steps into `dofile` relative to a custom working directory, hits a new breakpoint in that file and returns. Steps through dynamically loaded Lua without a backing file and inspects a local. |
| runner | Exercises the CLI, shebang, standard libraries, Unicode, arguments and varargs, globals, script-relative Lua and compiled modules, exit codes, invalid paths, syntax errors and runtime tracebacks. Each interpreter loads a matching build of [Module.c](../tests/Module.c). Compile-only probes verify grammar differences, reject bytecode and check that input never executes. |

For an individual failure, run `QT_QPA_PLATFORM=cocoa ctest --preset release -V -R '^debugger$'`. The test executable can capture a window with `LUAIDE_SCREENSHOT="$PWD/build/debugger.png"` set for this command. This hook is absent from the production binary.

A separate terminal check ran `build/LuaIDERunner --debug examples/hello.lua` with no listener. The process timed out, wrote a diagnostic to stderr and exited with status 1 without producing the greeting.

## Package and independence checks

```sh
cmake --build build --target verify_package
python3 scripts/upstream.py --check
python3 scripts/verify_standalone.py --deny-upstream ../o3de
```

The first command creates and tests the release ZIP. [package.py](../tests/package.py) verifies its SHA-256, unpacks it in a temporary directory with spaces, validates nested signatures and internal symlinks, and checks Qt load commands and plugins. It launches the **unmodified release executable** without arguments in a minimal environment. It uses lsof to check the loaded Qt frameworks and the sole listener at 127.0.0.1:6777. Each runner connects with `--debug`. Lua 5.5 runs two examples and each older runner prints its own `_VERSION`. The CLI suite loads a matching native module in each packaged interpreter. Only after those checks does a disposable copy receive the test driver and QtTest to run all GUI modes with the packaged runners. Neither test component is shipped.

The final command requires a Git checkout of this repository and the macOS sandbox-exec utility. It exports **committed HEAD** to a fresh temporary location. The child build, tests and packaging receive a minimal environment, isolated home and a macOS profile denying reads of both original directories. Probes must fail with PermissionError for both license files. This keeps the original directories intact and unavailable to the build. The script checks for source symlinks, installs the pinned tools into a new environment, downloads the archives again, builds, audits CMake, Ninja, compiler and linker paths, runs native CTest, indexes compiler dependencies, packages and runs the ZIP verification. A non-UTF-8 literal in Lua's link map is handled by scanning raw bytes. Pass `--keep /absolute/new/directory` outside the repository to retain the export. Omit `--deny-upstream` if the engine checkout is already absent.

The clean export passed with read denial in effect. The Release preset and a separate default Unix Makefiles build also compiled on the test host. See [progress](../PROGRESS.md) and the [report](report.md) for the recorded results.

## Manual verification checklist

These are instructions for human checks. Coverage of the same behavior through test actions does not verify every system dialog, physical key or display configuration.

1. Unzip the distribution in a new location. Open LuaIDE.app in Finder. Use **File → Open Folder** to select examples and open hello.lua. Confirm the native file chooser, drag and drop, resizing, tab selection, multiple monitors, dock relocation and restoration.
2. Work on copies. Create a file, enter a small function, try completion insertion, highlight, indent and fold it, then use Save As and reopen. Exercise the physical keyboard shortcuts, change a color and a font, and check edited text and layout after restart.
3. Follow the [quick start](quick-start.md). In hello.lua stop at 8, inspect `user.name`, step through lines 3, 4 and 9, then continue. With no arguments expect `Hello, LuaIDE!`. Toggle a gutter breakpoint with the mouse, open the other panels from View and navigate to a caller.
4. With program.lua as the fixed entry, open modules/counter.lua and place a breakpoint on line 4. Check the module path and stack. Clear the entry and run both error examples. In Script Output, click the syntax error on line 3, then the runtime error and its caller on lines 2 and 4. Run loop.lua, stop it, restart, then close the app and confirm its child exits.
5. Try read-only files, external edits, unsaved-close prompts and a keyboard with macOS function keys reserved. Use the Debug menu or hold Fn if necessary. Tests on other OS versions and interoperability with existing external O3DE targets remain open.
