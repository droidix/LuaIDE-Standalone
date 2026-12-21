# LuaIDE roadmap

| Stage | Architectural change | How we'll know it works |
| --- | --- | --- |
| 1 | Bundle the official macOS arm64 Lua Language Server (LuaLS) | A packaged LuaIDE provides language features offline without a separate installation. |
| 2 | Run LuaLS on LuaIDE's included Lua engine | The same language features pass the same tests with the official server executable removed. |
| 3 | Build a JetBrains-style shared code model | Editing, navigation, refactoring, debugging and plugins can use the same understanding of Lua code. |

**First LuaLS milestone — show live Lua errors in unsaved files.** Open [syntax-error.lua](examples/syntax-error.lua), see the error, finish the assignment and watch the error disappear without saving or running the script.

LuaIDE already provides syntax highlighting, folding, basic completion and a debugger. The selected Lua compiler reports the first syntax error in an unsaved script. Run and Debug also show clickable errors in Script Output. The [independent editor work](#independent-editor-work) can ship during any stage.

## Before LuaLS integration

- [x] Implement [optional workspace folders and Recent Folders](docs/workspace-folders.md). Start with **No Folder Open**, restore explicitly chosen folders and let users close or switch folders without losing edits. Keep the home directory out of the file tree and project index unless the user selects it.

## Stage 1. Bundle the official macOS server

Ship [LuaLS](https://github.com/LuaLS/lua-language-server) inside `LuaIDE.app` and run it as a separate process. Use the Language Server Protocol (LSP) for communication. Have commands and panels call a shared language services interface so they can keep working when the server host changes in stage 2.

### Connect LuaIDE to LuaLS

- [ ] Pin a LuaLS release with Lua 5.5 support. Bundle the macOS arm64 server, formatter, runtime files and notices. Default standalone projects to the Lua version bundled with LuaIDERunner.
- [ ] Verify the download checksum, sign the bundled executable and test the relocated app from a path with spaces. Store logs and caches in writable user directories.
- [ ] Start LuaLS with Qt's `QProcess`. Implement asynchronous JSON-RPC over standard input and output, capability negotiation, request cancellation and clean shutdown.
- [ ] Sync the active folder and document contents on open, edit, save, Save As and close. Handle untitled buffers, paths with spaces and folder changes.
- [ ] Test conversion between Qt and LSP positions with Unicode text, including emoji. Reject stale responses after edits or tab closure.
- [ ] Verify the packaged app works offline. If LuaLS stops, keep editing, Run and Debug available and offer a way to restart the server.

### Deliver live diagnostics

- [ ] Show syntax errors and warnings with underlines, gutter markers and hover messages. Preserve breakpoint and current execution indicators.
- [ ] Add a dockable Problems panel with severity, file, line and message. Open the location on activation and clear resolved issues.
- [ ] Expose diagnostic settings for unused variables, undefined globals and type checking. Respect project settings and LuaDoc annotations.
- [ ] Automate the first milestone with a temporary copy of the sample. Test rapid edits, multiple open files and recovery after a server restart.

### Store preferences as declarative Lua

Opening a repository or changing a personal preference must leave the working tree clean. Store local files under `~/Library/Application Support/LuaIDE/`. Create a shared project file only when the user explicitly chooses to share settings.

| File | Purpose |
| --- | --- |
| `settings.lua` | Global IDE preferences |
| `projects/<id>/settings.lua` | Personal overrides, window layout, open tabs, breakpoints, interpreter paths and debugger connections. Derive the ID from the canonical project folder path. |
| `contexts/<id>.lua` | Reusable host definitions, such as `standalone.lua`, `mod_lua.lua`, `warcraft3.lua`, `rpm.lua` and `wasm.lua` |
| `.luaproject.lua` in the repository | Optional shared project defaults for context, Lua version, libraries, formatting, diagnostics and run settings |
| Existing `.luarc.json` or `.luarc.jsonc` in the repository | Compatible LuaLS settings for projects that use other editors too |

Example `.luaproject.lua` for a map project. Omitting the Lua version lets the Warcraft III context supply it.

```lua
return {
    name = "My Warcraft III Map",
    lua = { context = "warcraft3" },
    libraries = { "lib/", "vendor/" },
    formatting = { indent = 4, useTabs = false },
    diagnostics = { unusedVariables = true },
    run = { entry = "war3map.lua", map = "MyMap.w3x" },
}
```

- [ ] Parse one `return` followed by a literal table. Allow nested tables, lists, strings, numbers, booleans, comments and trailing commas. Reject calls, functions, variable references, computed expressions and extra statements. Never execute settings or context files.
- [ ] Validate keys and types against a schema. Use it for completion, hover documentation and errors with file and line numbers. Keep the last valid settings when a reload fails.
- [ ] Resolve each setting in priority order from personal project overrides, shared project settings, context defaults and global preferences. For overlapping shared settings, prefer explicit `.luaproject.lua` values over existing LuaLS settings. Show where the effective value came from.
- [ ] Send validated analysis settings to LuaLS as data. Never pass a Lua project file to an executable configuration loader. Opening a project must never launch its scripts, plugins or setup commands.
- [ ] Preserve existing per-folder Run and Debug settings from [RunController](standalone/RunController.cpp). Keep machine-specific paths and connection details local when exporting project defaults.
- [ ] Test opening and reopening a clean Git checkout, changing personal preferences and rejecting a config containing a function call. Verify no code runs and no files or ignore rules change in the checkout.

### Choose a Lua version and context

The standalone **Lua version** dropdown is at the bottom right of the status bar. The planned **Context** dropdown will select the application that hosts the code. A host with its own runtime may need a different language target for compatibility checks.

- [x] Bundle Lua 5.1 through 5.5 and use the selected version for standalone Run, Debug and Restart. Keep existing sessions running on their original interpreter.
- [x] Recheck unsaved buffers and update syntax diagnostics, keyword highlighting, standard library completions and the Lua manual when switching standalone versions.
- [x] Remember a standalone version per project folder and a separate choice for loose files. Select Lua 5.5 to reset the override.

- [ ] Define the supported Lua versions and default for each host release. Offer **Context default** and only compatible targets from Lua 5.1 through 5.5 and LuaJIT. Show the effective version even when using the default.
- [ ] For a host with one supported version, such as a Warcraft III map, select it automatically and lock the version control. Explain which host release requires it. Verify the version against each supported game release before shipping its context.
- [ ] Enforce the same compatibility rules for the dropdown, setup wizard, saved preferences and shared files. If a saved version is incompatible, explain the conflict and use the context default. Preserve the previous context's selection when switching back.
- [ ] For hosts with an independent execution runtime, keep it unchanged when selecting the editor target and flag a known mismatch before Run or Debug.
- [ ] Restore the context and its version override together when reopening a project. Offer a way to reset to the context default.
- [ ] Load the active context's complete API for the selected host release, including globals, modules, types, constants, functions, callbacks and documentation. Use it for completion, signature help, hover, diagnostics and Go to Definition. Respect restrictions on standard libraries.
- [ ] Test switching an unsaved script from standalone Lua 5.1 to Warcraft III and back. Verify the version locks and unlocks, Lua 5.1 is restored, and obsolete API suggestions and diagnostics disappear without losing edits. Repeat with an incompatible shared override.

### Set up a host application

- [ ] Open a guided setup wizard from the context dropdown and Run and Debug Settings. Suggest detected paths and let the user choose the host version, executable or connection, entry point, working directory, arguments and module paths as applicable.
- [ ] Validate prerequisites and source mappings, offer a connection test and save a reusable Run and Debug configuration. Show whether the host supports launch, attach or editing only. Keep API assistance available without a running host.
- [ ] Use the declarative Lua subset for context definitions. Include host releases, allowed Lua versions, defaults, API annotations, wizard fields and supported Run and Debug actions. Reference installed integrations by ID. Keep executable integration code separate from configuration.
- [ ] Document how to add another host using a context file and API annotations, and when a new launch or debug integration is needed.

| Initial context | Editor support | Guided setup |
| --- | --- | --- |
| Standalone Lua CLI | Standard libraries and project modules | Choose the bundled runner or a local interpreter, script, arguments and working directory. Offer debugging through a compatible runner. |
| [Apache `mod_lua`](https://httpd.apache.org/docs/2.4/mod/mod_lua.html) | Request objects, handlers, hooks and Apache APIs | Select the development server, handler mapping and test URL. Check debugger attachment support. |
| Warcraft III map | Game natives, constants, events and map-defined symbols | Locate the map and its Lua sources, configure a test launch and identify available debugging tools. |
| [RPM](https://rpm.org/docs/6.0.x/man/rpm-lua.7) | Embedded Lua macros and scriptlets in spec files, with RPM APIs and source locations mapped back to the file | Select the RPM environment and a macro or scriptlet to test in isolation. |
| Browser WebAssembly (WASM) | Lua versions, standard libraries and JavaScript or browser APIs exposed by the selected runtime | Choose the runtime and page URL, map Lua sources and test the debugger connection. |

### Debug Lua in the browser

- [ ] Add a `wasm` context for Lua running inside a browser's WebAssembly runtime. Let users launch a development page or attach to a running session. Check whether the runtime exposes Lua debugging hooks and explain any missing capabilities.
- [ ] Connect LuaIDE's debugger to the browser runtime through a compatible adapter. Map Lua chunk names and URLs to local files so breakpoints, stepping and stack navigation use the original Lua source.
- [ ] Test with a browser page that calls a Lua function. Pause at a breakpoint, inspect locals and watches, step into a second Lua file and resume. Reload the page and verify that the debugger reconnects and restores breakpoints.

### Help while typing

- [ ] Show documentation and inferred types on hover, plus signature help with the active argument highlighted.
- [ ] Connect semantic autocomplete to the existing popup. Test local scope, table members, method calls and imported modules. Keep basic completion available offline if the server is unavailable.
- [ ] Expand keyword and function-call snippets supplied by LuaLS. Support editable placeholders, Tab, Shift+Tab and Escape.

### Navigate code

- [ ] Add Go to Definition and navigation back to the original cursor position. Test a jump from [program.lua](examples/program.lua) into [counter.lua](examples/modules/counter.lua).
- [ ] Build a dockable outline from document symbols and a workspace symbol search across files.
- [ ] Add Find References with grouped, clickable results. Highlight occurrences of the selected symbol and test two locals with the same name in different scopes.

### Format and display Lua

- [ ] Add Format Document and Format Selection. Apply each command as one undoable edit and respect tabs, spaces and project formatting settings.
- [ ] Improve Lua-aware auto-indentation using on-type formatting where available. Cover `then`, `else`, `function`, `end`, `repeat`, `until` and tables, including a local fallback.
- [ ] Add optional semantic coloring and inlay hints. Preserve the existing syntax colors when server results are unavailable.
- [ ] Compare LuaLS folding ranges with the existing fold gutter on functions, tables, long strings and comments before changing folding behavior.

### Refactor and fix code

- [ ] Offer quick fixes and other code actions at the cursor and from the Problems panel.
- [ ] Add symbol-aware Rename with a preview grouped by file. Flag conflicts and let users review ambiguous table fields or dynamic references.
- [ ] Apply multi-file edits to open buffers and unopened files. Check for stale or read-only files before writing. Test cancellation, failure recovery and undo.

## Stage 2. Run LuaLS on LuaIDE's included Lua engine

Bring the native dependencies and startup code into LuaIDE's build. Reuse the Lua engine already linked into [LuaIDERunner](standalone/Runner.cpp). Keep the stage 1 LSP client and editor features working while changing how the server starts.

### Implement the native requirements

- [ ] Compare the pinned release's [build rules](https://github.com/LuaLS/lua-language-server/blob/master/make.lua), [module registration](https://github.com/LuaLS/lua-language-server/blob/master/make/modules.cpp) and [bootstrap](https://github.com/LuaLS/lua-language-server/blob/master/make/bootstrap.lua) with LuaIDE's Lua 5.5.1 build. Record any required runtime patches or build options.
- [ ] Build or adapt the required native modules against the included Lua engine. Cover bee.lua services such as files and threads, LPegLabel for parsing and the EmmyLuaCodeStyle formatter. Verify module loading in worker states too.
- [ ] Package LuaLS scripts, metadata, localization, support libraries and license notices. Set up module search paths, arguments and writable directories before starting the service.
- [ ] Prototype `LuaIDERunner --language-server` as a dedicated process with its own Lua state. Keep project scripts and debugger initialization out of server startup. Reserve standard output for LSP messages.
- [ ] Compare that prototype with hosting LuaLS in a worker thread inside the IDE. Consider UI responsiveness, crash isolation and how to stop or restart the service before choosing a host.
- [ ] Prove the host can initialize, open an unsaved document, report and clear a diagnostic, and shut down cleanly.

### Verify compatibility and switch hosts

- [ ] Run the same integration tests against both hosts. Compare diagnostics, completion, navigation, formatting, rename and multi-file edits using the same LuaLS revision and project settings.
- [ ] Repeat the version and context switching tests on the included engine. Verify that the Lua version running LuaLS stays independent of the version selected for code checking.
- [ ] Test editing while a separate user script runs or pauses at a breakpoint. Restart the language service without disturbing that script.
- [ ] Compare startup time, typing latency, memory and package size. Document how to update and retest LuaLS and its native dependencies.
- [ ] Switch the packaged app to the included engine and remove the official server executable once the replacement passes the offline package and regression tests.

## Stage 3. Build a JetBrains-style shared code model

Use JetBrains' [Program Structure Interface](https://plugins.jetbrains.com/docs/intellij/psi.html) as a design reference. Give LuaIDE components a common way to inspect syntax, resolve references and propose edits. Hosting LuaLS on the included engine changes how it runs. This stage changes what the rest of the IDE can understand and extend.

### Combine local syntax with LuaLS analysis

- [ ] Evaluate an incremental parser such as Tree-sitter across the selectable Lua versions, incomplete code, Unicode and large files. Test edits inside nested blocks, long strings and comments.
- [ ] Share the active version and context with the parser, symbol index, inspections, refactoring tools and debugger. Map embedded Lua ranges back to host files for navigation, diagnostics and breakpoints.
- [ ] Maintain a syntax tree for each document revision. Use it for smart Enter, indentation, bracket matching, folding, syntax highlighting, function boundaries and structural editing.
- [ ] Add Expand and Shrink Selection from expression to statement, enclosing block and function.
- [ ] Extend the stage 1 interface with queries for declarations, scopes, references and inferred types. Build a project index for relationships that LuaLS cannot supply. Invalidate affected results after edits, file moves and folder changes.
- [ ] Keep LuaLS for diagnostics, type inference, documentation, semantic completion and navigation where it works well. Choose one provider for each result to avoid duplicate warnings, highlights or edits.

### Share the model across IDE features

- [ ] Use the same reference resolution for Go to Definition, Find References, occurrence highlighting and Rename. Test shadowed locals, closures, method calls and dynamic table keys.
- [ ] Add structural search and replace. For example, find assignments to a field of `Player` while skipping comments and unrelated tables. Preview uncertain matches.
- [ ] Add Introduce Variable and Extract Method. Check scope, captured variables, control flow and Lua's multiple return values before offering a transformation.
- [ ] Add Change Signature with caller updates and Safe Delete with a usage check. Surface unresolved references and reuse the multi-file preview and undo workflow.
- [ ] Combine inferred types with values from the selected paused stack frame in hover help and watches. Clearly label runtime values and clear them on resume.
- [ ] Let plugins contribute inspections, quick fixes and [references across languages and file types](https://plugins.jetbrains.com/docs/intellij/psi-references.html). Prototype an asset reference in `LoadTexture("assets/player.png")` with path completion, navigation, preview, missing-file warnings, usage search and updates on rename.

**Integration test** — Teach the IDE about the asset path once through a plugin. Verify that navigation, Find References and Rename all use that contribution, including after an unsaved edit and an undo.

## Independent editor work

### Native macOS window controls

- [ ] Replace the main window's upper-right buttons with the native macOS title bar and its red, yellow and green traffic lights at the upper left. Review how [StyleManager](Code/Framework/AzQtComponents/AzQtComponents/Components/StyleManager.cpp#L194) applies custom window decorations to dialogs and floating panels too.
- [ ] Verify close with unsaved changes, minimize, zoom, full screen and window dragging on macOS. Check that panels still detach, dock and restore correctly after relaunch.

### Fix existing behavior first

- [ ] Make the Autocomplete preference consistent for restored, newly opened and newly created files.
- [ ] Ignore brackets inside Lua strings and comments during bracket matching and Select To Brace.
- [x] Make syntax errors and stack frames in Script Output clickable, including when LuaLS is unavailable.
- [ ] Check that Comment and Uncomment preserve trailing whitespace and the final newline. Add a regression test for Select All.

### Search and editing

- [ ] Extend Find and Replace to unopened files in the active folder. Include unsaved buffer contents once per file and preview replacements before writing.
- [ ] Support regex capture groups in replacement text. Document the syntax and test escaped literals and zero-width matches.
- [ ] Add same-file split views with independent cursors and scrolling over a shared document and undo history.
- [ ] Add toggleable soft wrap and keep line numbers, breakpoints and folding aligned with wrapped lines.
- [ ] Add multi-caret editing and Select Next Occurrence, with one undo step per edit.
- [ ] Add rectangular selection and column editing, including lines containing tabs.
- [ ] Support user-defined snippets with a template editor and reuse the placeholder controls from stage 1.

### Further candidates

- [x] Compile unsaved text with the selected bundled interpreter after a short typing pause without executing it.
- [ ] Coordinate the compiler check with LuaLS. Use the compiler when LuaLS is unavailable and clear fallback diagnostics when LuaLS returns.
- [ ] Add a diff view for unsaved changes and external file changes.
- [ ] Add keyboard macro recording and playback.
- [ ] Add an optional minimap with a visible viewport indicator.
- [ ] Evaluate an editor extension API for commands, menus and panels.

## Longer-term language support

### Luau

- [ ] Recognize `.luau` files and let a project context select Luau for `.lua` sources. Show Luau as a distinct language in the status bar and remember the selection per project.
- [ ] Add Luau syntax highlighting, indentation and folding. Integrate a Luau language service for type checking, diagnostics, completion, hover and navigation through the shared language services interface.
- [ ] Add a standalone Luau context to the setup wizard. Use a compatible Luau runtime for Run and expose Debug when a compatible debugger is configured.
- [ ] Open Lua and Luau files side by side. Verify that Luau type annotations and completions work without triggering Lua diagnostics, and that ordinary Lua files retain their selected version and APIs.
