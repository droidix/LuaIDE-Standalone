# Standalone LuaIDE

The O3DE Lua editor and debugger for ordinary Lua programs on **macOS, Apple Silicon**. Open a script or a folder and run or debug Lua in a separate LuaIDERunner process. The application keeps the original Qt editor, docking system, breakpoint gutter, stack, locals and watch panels. All required O3DE source is here. You can build and run it without an engine checkout, registered project, game, Editor or Asset Processor.

[Quick start](docs/quick-start.md) · [Build guide](docs/building.md) · [Tests](docs/testing.md) · [Limitations](docs/known-limitations.md) · [Editor roadmap](ROADMAP.md) · [Extraction report](docs/report.md)

## Build and launch

Use a native arm64 shell with Xcode, its command-line tools and Python 3.9+. From the repository root run

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r scripts/requirements.txt
cmake --preset release
cmake --build --preset release
ctest --preset release
open build/LuaIDE.app
```

The first configure downloads pinned, hash-checked Qt 6.12.0, Lua 5.1 through 5.5, mimalloc and RapidJSON archives. The default CMake generator also works with `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` and `cmake --build build --parallel 5` in a fresh directory. See [building](docs/building.md) for cache, toolchain and package details.

For a relocatable app, close the IDE and run `cmake --build build --target verify_package`. This creates and tests `dist/LuaIDE-1.0.0-macOS-arm64.zip`. Unzip it and open LuaIDE.app. The package includes all five runners, Qt frameworks and plugins, license texts and editable examples. It is ad-hoc signed and has no Apple notarization.

## Open a script or folder

Use **File → Open…** (⌘O) to work on a single script. Run and Debug use the active script and its own directory. Press **⌘W** to close the active tab. The **Lua Files** panel starts with **No Folder Open**.

Choose **Open Folder…** (⇧⌘O) for the file tree and per-folder Run and Debug settings. Switch with **File → Recent Folders** or click the folder name above the tree. **File → Close Folder** keeps your tabs, edits and breakpoints. Customize restoration and history in **Settings → General → Startup**. See [workspace folders](docs/workspace-folders.md).

## Choose a Lua version

Use the **Lua 5.5** dropdown at the bottom right to select Lua 5.1, 5.2, 5.3, 5.4 or 5.5. The selection applies to all open tabs and the next Run, Debug or Restart. A script already running keeps its current interpreter. LuaIDE remembers the choice separately for each folder and for loose files. Choose **Lua 5.5** to reset it.

Changing versions rechecks unsaved text without executing or saving it. Click the syntax message in the status bar to jump to the first error. Keyword highlighting, standard library completions and **Help → Lua Documentation** follow the selected version. These features work without LuaLS.

## Try the debugger

1. Choose **File → Open Folder** and select [examples](examples). Open [hello.lua](examples/hello.lua) in the Lua Files panel. You can also drop a folder onto the main window or pass a folder and files to the executable.
2. Put the cursor on line 8, `local text = greet(user)`. Press **F9** and then **F5**. In **View**, open **Stack**, **LUA Locals** and **Watched Variables**. Expand `user` and inspect `name`.
3. Press **F11** to enter `greet`, **F10** to step over the assignment, **Shift+F11** to return and **F5** to finish. Script Output should show `Hello, LuaIDE!`. Use the Debug menu if macOS reserves the function keys.

For syntax errors and stack traces, click an underlined `file:line` in **Script Output** to jump to the source. Hover for the full path. [Try the error examples](docs/quick-start.md#jump-from-an-error-to-the-source) without installing LuaLS.

| Action | Shortcut on macOS |
| --- | --- |
| Run Without Debugging | Option+F5 or Command+F5 |
| Debug Script or Continue | F5 |
| Toggle Breakpoint | F9 |
| Step Over, In, Out | F10, F11, Shift+F11 |
| Stop | Shift+F5 |
| Restart last run or debug session | Command+Shift+F5 |

**Debug → Run and Debug Settings** stores an entry script, working directory and arguments per folder. Empty fields select the active file and its parent directory. Relative settings use the open folder. Use double quotes for arguments containing spaces. Run and Debug automatically save the entry. Save any modified modules separately.

## Run from Terminal

```sh
build/LuaIDERunner examples/hello.lua "Grace Hopper"
build/LuaIDERunner --cwd examples program.lua
build/LuaIDERunner-5.1 examples/hello.lua
build/LuaIDERunner-5.4 --check < examples/hello.lua
# With LuaIDE already running and idle
build/LuaIDERunner --debug examples/hello.lua
```

The CLI accepts `LuaIDERunner [--debug] [--cwd directory] [--] script.lua [args...]`. In `LuaIDE.app/Contents/MacOS`, `LuaIDERunner` runs 5.5 and `LuaIDERunner-5.1` through `LuaIDERunner-5.4` run the indicated releases. Each supports `--check` to compile source from standard input without running it. Script execution passes `arg` and varargs, searches beside the entry for Lua and native modules, and reports errors to stderr. Ordinary success returns 0, script or attachment errors return 1 and invalid options or paths return 2. Explicit `os.exit` codes propagate.

Only run trusted scripts and native modules. They have your normal account privileges. The debugger uses the original RemoteTools and AzNetworking transport on `127.0.0.1:6777`. Use one target at a time on a trusted machine. The protocol has no authentication.

## Source and maintenance

This extraction follows [O3DE 3a8c16637ba348e570bcb53b113a2a0a16232ed4](https://github.com/o3de/o3de/tree/3a8c16637ba348e570bcb53b113a2a0a16232ed4). See the [application architecture](docs/architecture.md), [debugger architecture](docs/debugger-architecture.md), [dependency graph](docs/dependency-analysis.md) and [reduction history](docs/dependency-reduction.md).

[Provenance and manifests](docs/upstream-provenance.md) distinguish imported, adapted and new files. Use `python3 scripts/upstream.py --check` to audit the tree. The [update procedure](docs/upstream-updates.md) covers comparing later revisions. [Progress](PROGRESS.md) records build and validation milestones.

The upstream license terms are in [LICENSE](LICENSE), [Apache 2.0](LICENSE_APACHE2.TXT) and [MIT](LICENSE_MIT.TXT). See [third-party notices](THIRD_PARTY_NOTICES.md) for other components.
