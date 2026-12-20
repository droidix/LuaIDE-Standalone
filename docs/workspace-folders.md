# Optional workspace folders and Recent Folders

**Implemented · Before [LuaLS integration](../ROADMAP.md#stage-1-bundle-the-official-macos-server)**

LuaIDE is ready to edit a single script on first launch. The **Lua Files** panel starts with **No Folder Open**. Only an explicit folder choice creates a workspace. On later launches, LuaIDE restores the folder the user left open by default.

## What the user sees

Keep the panel visible on first launch. Hide the filename filter and tree until a folder opens. Leave the editor available for new and existing scripts.

```text
First launch                       After closing a folder

Lua Files                      ×   Lua Files                      ×
────────────────────────────────   ────────────────────────────────
        No Folder Open                     No Folder Open

  Open a folder to browse             [ Open Folder… ]
  and manage your Lua files.          or drag a folder here

       [ Open Folder… ]            Recent Folders
     or drag a folder here           WarcraftMap
                                     ~/Projects/WarcraftMap

                                     LuaScripts
                                     ~/Development/LuaScripts
```

Show up to five recent folders below the button. Each row opens that folder. Hide the section when history is empty. The complete list is available under **File → Recent Folders**.

When a folder opens, reveal the panel and show its name above the filter and tree. Clicking the name opens the recent folder switcher. The **…** menu offers **Open Folder…**, **Recent Folders**, **Reveal in Finder**, **Copy Folder Path**, **Project Settings…** and **Close Folder**. Hiding the panel with **×** leaves the workspace active.

## File menu

| Command | Behavior |
| --- | --- |
| Open… (⌘O) | Open individual files. Leave the active folder unchanged. |
| Open Folder… (⇧⌘O) | Choose a folder. Cancel leaves the current workspace and history untouched. |
| Recent Files ▸ | Open a recent script. Keeps the file history from **Open Recent**. |
| Recent Folders ▸ | Open a recent folder or choose **Clear Recent Folders**. Disable the submenu when empty. |
| Close Folder | Return to **No Folder Open**. Disable when no folder is active. |

Group the two recent lists after **Open Folder…**. Put **Close Folder** beside **Close** and **Close All**, which continue to act on documents.

## Launch and restore

| Situation | Result |
| --- | --- |
| First launch or previous session ended with no folder | Show **No Folder Open**, even if folder history exists. |
| Normal launch with a previously open folder | Restore it if available and restoration is enabled. |
| A folder is passed on the command line, dropped or selected from history | Open that folder. An explicit launch folder takes precedence over restoration. |
| A file is passed on the command line, dropped or opened from Recent Files | Open the script. Follow normal folder restoration at startup and preserve any active folder in a running window. Never adopt the script's parent automatically. |
| Last folder was deleted, disconnected or is inaccessible | Show the empty panel with the unavailable path, **Retry** and **Open Folder…**. Keep the history entry so a removable drive can return. |
| Opening another folder fails | Keep the current workspace intact. Explain the failure and offer **Retry**. |

The file picker remembers its own starting directory. It may start in the active project, a recently browsed directory or the home folder. Browsing, opening or saving a file never selects that directory as the workspace. Users can still explicitly choose their home folder.

## Closing and switching

Preserve open tabs, unsaved edits, undo history and breakpoints across both actions. Validate the new folder before switching. Clear the old filter and tree, release folder watchers and indexes, and deactivate the old project settings. Load the new folder's settings on a successful switch.

| Feature | No folder open | Folder open |
| --- | --- | --- |
| Run and Debug | Active script with its own directory as the default working directory | Project settings, including any configured entry script |
| Context and Lua version | Standalone context and global preferences | Project context and compatible version |
| Completion and diagnostics | Open scripts and standard libraries | Project files, libraries and host APIs |
| Search and indexing | Current or open documents only | Folder-wide operations available |

**Project Settings…** opens the existing per-folder **Run and Debug Settings**. LuaIDE currently runs the bundled standalone Lua version in both modes. [Host contexts and Lua version selection](../ROADMAP.md#choose-a-lua-version-and-context) are a later roadmap item. The last two rows describe the intended behavior as language services and folder search arrive. With no workspace, LuaIDE never scans or watches the home directory, working directory or a script's parent as an implicit project.

## Local preferences and history

Under **Settings → General → Startup**, choose **Restore last open folder** (default) or **Start without a folder**. Open files and folder expansion are restored independently and default to on. The recent folder limit defaults to 10. Set it to 0 and save to clear and disable folder history. The open tabs are shared across projects.

- Store the active folder, recent folders and file picker location separately in local preferences. Leave the repository untouched.
- On upgrade, honor an explicit `workspace/projectFolder` choice. Ignore ambiguous legacy working directories and automatic home-directory defaults.
- Add successfully opened folders most recent first. Deduplicate by canonical path. Abbreviate the home directory with `~` and show enough of the parent path to distinguish identical folder names.
- **Close Folder** clears the saved active folder and retains history. **Clear Recent Folders** clears only folder history. Neither action changes Recent Files.

## Acceptance checks

The [workspace and folders tests](testing.md) cover these scenarios. They simulate a disconnected volume by moving the folder away between launches and putting it back before **Retry**.

- [x] Launch with fresh preferences. Confirm the home directory never appears in the panel, even briefly. Open and run a loose script, then restart without acquiring a workspace.
- [x] Open a folder, hide the panel and relaunch. Verify the folder remains active. Close the folder, relaunch and verify the empty state with a recent entry.
- [x] Switch between folders with a modified tab and a breakpoint. Verify both survive, undo still works and the old project's entry script is no longer selected.
- [x] Open two folders with the same name and reopen one through a symlink. Verify distinct labels, ordering, deduplication, the five-row panel limit and the configured menu limit.
- [x] Disconnect a volume, restart, reconnect and retry. Verify a failed switch or cancelled picker never displaces a working folder.
- [x] Clear folder history and verify Recent Files and the active workspace are unchanged. Test **Start without a folder** with and without an explicit folder argument.
