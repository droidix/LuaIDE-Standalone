# LuaIDE for macOS on Apple Silicon

Unzip the package into a writable folder. Open LuaIDE.app, choose **File → Open Folder** and select the included examples folder. Open hello.lua. Use the Debug menu if macOS reserves a function key.

To work without a project, use **File → Open…** (⌘O) or drop a script on the editor. The file picker remembers the last script directory separately. Opening or saving a script leaves the workspace unchanged.

Choose **File → Open Folder…** (⇧⌘O) or drop a folder to browse it. Click the folder name above the tree to switch projects. The **…** menu includes **Project Settings…** and **Close Folder**. Closing a folder keeps all open scripts and edits. The **×** only hides the panel. Choose **View → Lua Files** to bring it back.

LuaIDE restores the last open folder by default. In **Settings → General → Startup**, choose **Start without a folder** or adjust open-file restoration, folder expansion and the recent folder limit. **File → Recent Folders** and **File → Recent Files** have separate histories.

LuaIDE marks read-only scripts in the tab title. Use **File → Save As** to create an editable copy. If you change permissions in Finder, switch back to LuaIDE to refresh the tab.

**View → Show Whitespace** shows or hides space and tab markers in every script. The markers start hidden. LuaIDE remembers your choice across launches.

## Choose a Lua version

Click **Lua 5.5** at the bottom right. LuaIDE bundles Lua 5.1, 5.2, 5.3, 5.4 and 5.5. Your choice applies to all open scripts and the next Run, Debug or Restart. Switching leaves a running script alone. LuaIDE saves the choice on this Mac for the open folder, with a separate choice for sessions without a folder. Selecting **Lua 5.5** restores the default.

Try typing `local n <const> = 42` in a new document. With Lua 5.1 selected, click the error in the status bar to jump to the line. Switch to Lua 5.4 and the error clears. This check reads unsaved text without saving or running it. Completion suggestions and **Help → Lua Documentation** also follow the selected version.

## Run and debug

* **Run Without Debugging** runs the active file in a separate process. Check the Script Output dock.
* Put the cursor on line 8, press **F9** to toggle a breakpoint and press **F5** to debug.
* In the View menu, open **Stack**, **LUA Locals** and **Watched Variables**. At line 8, expand `user` and inspect `name`. Use the new-watch row to watch `user`.
* Press **F11** to enter `greet`. **Stack** shows `greet` at line 3 above its caller, `(main)` at line 8. Hover over a filename to see its full path. Double-click any cell in a row to jump to its source. Locals still show the paused function.
* Press **F10** to step over the assignment, **Shift+F11** to return and **F5** to continue. **Shift+F5** stops a run.
* Use **Debug → Run and Debug Settings** for arguments, working directory or a fixed entry script. Clear the entry to follow the active file again. Run and Debug save the selected entry first. Save edited modules separately.

## Jump from an error to the source

In **Script Output**, click an underlined filename and line number to open the script at that line. Hover to see the full path. You can drag across links to select text for copying. This works with Run and Debug, with or without LuaLS or an open workspace.

Try running `runtime-error.lua` from the examples. Click `runtime-error.lua:2` to see where the error was raised, then click `runtime-error.lua:4` to see the call that led to it. Native `[C]` frames, string chunks and locations without an identifiable local file stay plain text.

## Run from Terminal

The runner is also available from Terminal. From the unzipped folder run

```sh
./LuaIDE.app/Contents/MacOS/LuaIDERunner examples/hello.lua Andy
./LuaIDE.app/Contents/MacOS/LuaIDERunner-5.1 examples/hello.lua Andy
./LuaIDE.app/Contents/MacOS/LuaIDERunner-5.4 --check < examples/hello.lua
```

The unsuffixed runner uses Lua 5.5. Use the suffix `-5.1`, `-5.2`, `-5.3` or `-5.4` to select an older runtime in Terminal. Native modules must match the selected Lua version and Mac architecture.

The app is ad-hoc signed and has no Apple notarization. Only run scripts and native modules you trust. They have your normal account privileges. The debugger listens on 127.0.0.1 port 6777. Use one debug target at a time. License texts are in LuaIDE.app/Contents/Resources/Licenses.
