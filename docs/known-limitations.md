# Known limitations

## Platform and distribution

* Only macOS on Apple Silicon has a complete platform selection, dependency pins and package. The tested host is macOS 27.2.1. The 14.4 deployment setting has not been verified on an older machine. Retained other-platform source is useful for future ports.
* The package is ad-hoc signed. It has no Developer ID signature or Apple notarization. Internet-downloaded copies may face macOS launch restrictions.
* Use a writable folder for user projects. The editable examples live beside the app. The first source build needs the [pinned tools and archives](building.md). The packaged app needs neither a compiler nor a separate Qt installation.
* The upstream libraries still emit compiler warnings, including inconsistent use of `override` and unhandled enum values in some switches. Automated Cocoa launches can report repeated window visibility and text input server messages. The Find Results highlighter uses the legacy `OpenSans` family name, which can prompt a Qt font fallback warning. The port-conflict test deliberately triggers a bind warning.

## Documents and execution

* The folder browser filters Lua files. The original Find dialog supports the current document and all open files. The disabled engine asset-catalog search is outside this extraction. The editor stores UTF-8 text. Save As requires a new destination or the same file.
* Run and Debug save the selected entry automatically. Save edited modules separately. The run settings belong to the selected folder and a configured entry overrides the active tab. Arguments follow Qt's `QProcess::splitCommand` quoting rules. There is no shell expansion.
* The IDE captures UTF-8 stdout and stderr. Script Output is bounded to 5,000 blocks and approximately 512 Ki characters. Use the CLI runner for interactive stdin or to redirect raw output. Stop controls the owned runner. A script can create independent processes with the standard libraries.
* Use trusted scripts and native modules. They run with your account privileges, including filesystem access. Process separation is for crash isolation.
* A single Lua version applies to all open tabs. The bundled compiler reports the first syntax error in each buffer. Type checking, missing globals and unavailable library calls require further language analysis. Native modules must match the selected Lua ABI and host architecture. O3DE-specific game bindings, asset catalogs, game entities and Gem services are absent.

## Debugger

* Use one IDE and one target at a time. The host binds TCP 127.0.0.1 port 6777. A conflict prevents a local debug launch. There is no authentication or encryption. Use the debugger on a trusted local machine. Remote hosts cannot connect to this listener. An external O3DE editor or game was not used for interoperability testing.
* A breakpoint needs an executable line. Comments and blank lines produce no Lua line events. The loaded code and saved line numbers can diverge after an edit during execution. Restart after source changes. Chunks created by `load` can have a line number without a corresponding file.
* Live command processing needs Lua instruction events. Replacing the debug hook from a script or spending a long time in native code can interrupt stepping or delay detach. The IDE can still stop its child.
* Stack text uses the inherited 4,096-byte response buffer. The locals pane follows the paused frame. Double-clicking a caller navigates to its source. Watches accept value paths. General expression evaluation is unavailable. Inspection limits and protected lookups are described in [debugger architecture](debugger-architecture.md). User-defined metamethods may have side effects.
* The automated tests exercise the native controls, debugger and CLI. See [manual verification](testing.md) for remaining interactions, including system dialogs, hardware key routing and dock rearrangement.
