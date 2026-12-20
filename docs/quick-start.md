# LuaIDE for macOS on Apple Silicon

Unzip the package into a writable folder. Open LuaIDE.app, choose **File → Open Folder** and select the included examples folder. Open hello.lua. Use the Debug menu if macOS reserves a function key.

After a restart, **File → Open** starts in the project folder you chose. Without a project, it uses the folder of the most recent script in **Open Recent**, or your home folder if that location is unavailable.

LuaIDE marks read-only scripts in the tab title. Use **File → Save As** to create an editable copy. If you change permissions in Finder, switch back to LuaIDE to refresh the tab.

**View → Show Whitespace** shows or hides space and tab markers in every script. The markers start hidden. LuaIDE remembers your choice across launches.

* **Run Without Debugging** runs the active file in a separate process. Check the Script Output dock.
* Put the cursor on line 8, press **F9** to toggle a breakpoint and press **F5** to debug.
* In the View menu, open **Stack**, **LUA Locals** and **Watched Variables**. At line 8, expand `user` and inspect `name`. Use the new-watch row to watch `user`.
* Press **F11** to enter `greet`. **Stack** shows `greet` at line 3 above its caller, `(main)` at line 8. Hover over a filename to see its full path. Double-click any cell in a row to jump to its source. Locals still show the paused function.
* Press **F10** to step over the assignment, **Shift+F11** to return and **F5** to continue. **Shift+F5** stops a run.
* Use **Debug → Run and Debug Settings** for arguments, working directory or a fixed entry script. Clear the entry to follow the active file again. Run and Debug save the selected entry first. Save edited modules separately.

The runner is also available from Terminal. From the unzipped folder run

```sh
./LuaIDE.app/Contents/MacOS/LuaIDERunner examples/hello.lua Andy
```

The app is ad-hoc signed and has no Apple notarization. Only run scripts and native modules you trust. They have your normal account privileges. The debugger listens on 127.0.0.1 port 6777. Use one debug target at a time. License texts are in LuaIDE.app/Contents/Resources/Licenses.
