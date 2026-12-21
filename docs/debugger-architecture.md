# Debugging an ordinary Lua file

The editor, debugger component, RemoteTools, script agent and Lua hook are the O3DE implementations. The additions in [RunController](../standalone/RunController.cpp) and [DebugSession](../standalone/DebugSession.cpp) supply the child process and the application ticks a game would normally provide. The IDE and runner are separate executables. Run Without Debugging does not start the agent.

## From F5 to the first line

```mermaid
sequenceDiagram
    participant UI as LuaIDE window and context
    participant Tool as LUADebuggerComponent
    participant Net as RemoteTools over AzNetworking
    participant Agent as LuaIDERunner and ScriptDebugAgent
    participant VM as ScriptContextDebug and Lua
    UI->>Agent: QProcess with --debug, local entry and arguments
    Agent->>VM: Load file without executing it
    Agent->>Net: Register Default and connect to LuaRemoteTools
    Net-->>UI: Endpoint joined, select target
    Tool->>Net: EnumContexts, AttachDebugger
    Net->>Agent: Attach to Default
    Agent->>VM: Enable stack, line and command callbacks
    Agent-->>Tool: AttachDebugger Ack via RemoteTools
    UI->>Tool: Synchronize saved breakpoints, then StartRunner
    Tool->>Agent: AddBreakpoint requests, then StartScript via RemoteTools
    Agent->>VM: Protected call of the already loaded chunk
    VM-->>Agent: Breakpoint callback
    Agent-->>Tool: BreakpointHit with source and line
    Tool-->>UI: Update source, stack and variable views
    UI->>Tool: Step or continue
    Tool->>Agent: Resume command via RemoteTools
    Agent->>VM: Return from breakpoint callback
```

1. The IDE hosts `LuaRemoteTools` on IPv4 loopback port 6777. The Mac TCP implementation binds to loopback. RemoteTools' client address is also 127.0.0.1. Before launching a debug child the IDE checks that it owns a listener and retries a failed bind. A conflict leaves ordinary execution available.
2. [Runner.cpp](../standalone/Runner.cpp) creates the Lua state, calls `luaL_loadfile` and forwards the loaded function and arguments to the debug session. A syntax error is reported before attachment. The session uses a compact AZ component application with the networking, RemoteTools and script agent descriptors. It registers the context as `Default` on ScriptDebugAgentBus.
3. The original target selector, context selector and attachment button track the RemoteTools endpoint. [LUADebuggerComponent.cpp](../Code/Tools/LuaIDE/Source/LUA/LUADebuggerComponent.cpp) translates the editor EBuses into reflected AzFramework requests and dispatches replies. [ScriptDebugMsgReflection.cpp](../Code/Framework/AzFramework/AzFramework/Script/ScriptDebugMsgReflection.cpp) and the agent descriptor supply the serialization metadata. Generated RemoteTools packets carry the serialized messages.
4. After the attachment acknowledgment, [Context::OnDebuggerAttached](../Code/Tools/LuaIDE/Source/LUA/LUAEditorContext.cpp) updates the debug controls and watches, then resends the stored breakpoints. The IDE sends `StartScript` only to the [five bundled runner names](../standalone/LuaVersion.cpp), `LuaIDERunner` and `LuaIDERunner-5.1` through `LuaIDERunner-5.4`. This is an additional request CRC within the existing `ScriptDebugRequest` envelope. Processing the queue in order lets even a breakpoint on the first executable line take effect before the script runs. No script bytes travel in this request. The runner times out after 15 seconds without the handshake.
5. The original [ScriptDebugAgent](../Code/Framework/AzFramework/AzFramework/Script/ScriptRemoteDebugging.cpp) acknowledges, validates and processes requests. A separate executable name or an older IDE without the startup request cannot complete this standalone handshake. Compatibility with a separate O3DE installation has not been exercised.

## While running and paused

[ScriptContextDebug.cpp](../Code/Framework/AzCore/AzCore/Script/ScriptContextDebug.cpp) owns breakpoints, step depth, stack recording and value access. A small dispatcher forwards the engine's call, return, tail call and line events. It also receives a count event every 4,096 VM instructions. At most once per five milliseconds those events tick AZ and process commands on the script thread. This allows breakpoint changes, detach and reattach while the script runs. A command callback can remove its own context during detach, so it retains a local copy for the duration of the call.

A breakpoint blocks the Lua thread in the agent callback. The agent exchanges commands, forces network updates and sleeps for a millisecond between iterations. Step In, Over, Out and Continue leave that loop. An explicit detach allows the script to resume. A lost endpoint clears the desired target and the IDE's paused state. Stop and Restart control the child process even when no Lua hook is running.

* The breakpoint panel and gutter share the context's saved document map. Lua source names use `@` for files. The protocol and editor use one-based lines and Qt text blocks use zero-based indices. Paths are resolved in the target for relative `dofile` and `loadfile` sources. A generated chunk can report its execution line in the status bar without a corresponding document.
* The Stack panel shows the line, function and script for each source frame. It uses the name Lua reports at the call site and omits argument values. Top-level code appears as `(main)`. Unnamed functions show their definition line, for example `(anonymous, line 20)`. Double-clicking a caller opens its source. Locals stay on the paused frame.
* If a hook starts mid-function or the paused coroutine differs, the debugger can rebuild up to 128 frames from that thread. The original agent sends a stack text buffer of 4,096 bytes.
* The locals and watched variables trees use the original enumeration, get-value and set-value requests. Dotted lookups run through a protected Lua call. An unavailable value is displayed as `<invalid>`. Metamethods may still execute script code. Cycles, excessive depth and oversized data are bounded during inspection. A read has a 512-node budget, a depth limit of 16 and a 128 KiB string budget. Oversized or binary strings can appear as a read-only byte count. Plain integer reads preserve Lua's integer precision.

## Verification and trust

The [test matrix](testing.md) records the real GUI and runner sessions, including source positions, recursion, modules, coroutines, variable mutation and a busy loop. The command-line form `LuaIDERunner --debug entry.lua` can also attach to an already running idle IDE. Script Output receives the streams of children started by the IDE. A runner started from Terminal writes to Terminal.

Use one target at a time on a trusted local machine. Loopback limits reachability. The protocol has no authentication or encryption. The separate process provides fault isolation only. Lua's standard libraries and native modules have the current user's access. A script replacing its hook with `debug.sethook` or blocking in native code can interrupt stepping or delay command processing.
