# Source provenance

The baseline is Open 3D Engine [3a8c16637ba348e570bcb53b113a2a0a16232ed4](https://github.com/o3de/o3de/commit/3a8c16637ba348e570bcb53b113a2a0a16232ed4), “Fix Non-Unity AzFramework compilation (#20430)”. The extraction used the local sibling `../o3de`. That path is only relevant for optional maintenance and reporting. Its Git checkout was shallow. Its pointer files do not represent the size of a fully downloaded O3DE asset collection.

## Inventories

| Record | Meaning |
| --- | --- |
| [upstream-commit.txt](upstream-commit.txt) | Full Git object name of the baseline |
| [upstream-files.tsv](upstream-files.tsv) | Destination, original path, original Git blob ID and original content SHA-256 for each of 2,352 imports |
| [modified-upstream.tsv](modified-upstream.tsv) | Locally adapted paths with their **current** SHA-256 hashes |
| [standalone-files.txt](standalone-files.txt) | New repository paths, including supporting license texts and these inventories |
| [dependency-files.tsv](dependency-files.tsv) | Per-file build role, observed consumers and link-map evidence |
| [Extraction report](report.md) | Measured counts, bytes and line totals with the measurement procedure |

The layout preserves all upstream paths except `LICENSE.txt`, which became [LICENSE](../LICENSE). Copyright and license headers remain in the imported sources. The Apache and MIT license files accompany that notice. [Third-party notices](../THIRD_PARTY_NOTICES.md) describe the other software and bundled license texts.

137 paths were Git LFS pointers to 133 distinct objects at the pinned revision. The Git blob column identifies the **pointer**. The SHA-256 column identifies the resolved object from the pointer's `oid`. This repository stores regular files containing the actual data, including fonts, icons and images. No LFS filters or external source symlinks are required.

## Local changes

* The application, LegacyFramework and UI framework use local paths and settings, explicit component registration and filesystem documents. The local source control provider reports file status. The reflected property editor keeps the preference widgets and omits entity editing.
* Editor changes are concentrated in the context, window, view and existing Qt controls. They cover folders, source identity, text encoding, saving, search results, tab focus, macOS shortcuts and font, library completions, the debugger and the runner actions.
* The agent, ScriptContextDebug, RemoteTools and TCP changes handle startup ordering, loopback access, port ownership and shutdown, live inspection and ordinary desktop Lua files. [Debugger architecture](debugger-architecture.md) explains the protocol boundary.
* The top-level build, dependencies and packet configuration, runner and process controller, scripts, examples and tests are maintained here. The packet generator itself is the upstream file. No extracted library source is downloaded at build time.

The [dependency analysis](dependency-analysis.md) and [reduction history](dependency-reduction.md) describe excluded components. The [update procedure](upstream-updates.md) explains how to audit current hashes, review a new revision and regenerate the inventories.
