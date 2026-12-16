# Standalone extraction

* Analyzed O3DE revision `3a8c16637ba348e570bcb53b113a2a0a16232ed4` and imported a path-preserving subset. Restored LFS resources against their content hashes.
* First working macOS arm64 build with Apple Clang 21, Qt 6.12.0 and Lua 5.5.1. Standalone LuaIDE.app opened, and lsof showed TCP 127.0.0.1 port 6777. The Cocoa test linked with the same application objects opened a writable Lua file with spaces and mixed case, found the editor and docks, captured the rendered window and closed normally. The image showed the upstream highlighter, line numbers, fold indicators, toolbars, log and reference panel. Issues seen at this milestone include stale Gem and Perforce labels and a listener shutdown warning.
