# Build and package LuaIDE

## Supported host

Use Apple Silicon macOS with a native arm64 shell, Xcode including the macOS SDK and command-line tools, and Python 3.9 or newer with `venv` and pip. The tested combination was macOS 27.2.1 (26B131), Xcode 27.2 (27B52), Apple Clang 21 and Python 3.11.0. The deployment target is 14.4 to match the bundled Qt SDK. Only the tested host has been verified. This tree currently configures for macOS arm64.

No O3DE checkout, Git LFS, project registration, engine installation, home-directory O3DE manifest, Homebrew Qt or system Lua is needed. The first configure requires HTTPS access to the URLs in [Dependencies.cmake](../cmake/Dependencies.cmake). Use a regular user account. Build paths with spaces are supported.

## Build

Start in the repository root. Install the pinned build tools in an isolated environment.

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r scripts/requirements.txt
cmake --preset release
cmake --build --preset release
ctest --preset release
```

This uses Ninja, a five-job compilation pool and up to three Qt generator workers. Keep the environment active for later builds. The tests need TCP port 6777 on loopback. Close any running LuaIDE before testing. The default Qt test backend is offscreen. Use `QT_QPA_PLATFORM=cocoa ctest --preset release` in a logged-in desktop session for native windows.

The standard CMake workflow also works. Choose one generator per build directory. With Unix Makefiles, limit parallelism to suit memory availability.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 5
ctest --test-dir build --output-on-failure
```

Launch the development bundle or the standalone CLI from the repository root.

```sh
open build/LuaIDE.app
build/LuaIDERunner examples/hello.lua Ada
```

To select a folder and an initial file, use `build/LuaIDE.app/Contents/MacOS/LuaIDE examples examples/hello.lua`. Quit the running instance first if testing startup. This development bundle uses the build tree's Qt runtime. Use the distribution bundle below when moving the app.

## External packages

| Name | Version | How it enters the build |
| --- | --- | --- |
| CMake and Ninja | 3.31.6 and 1.11.1.4 | [Python requirements](../scripts/requirements.txt), minimum CMake 3.28 |
| Jinja2 and MarkupSafe | 3.1.6 and 3.0.4 | Python environment used by the retained AzAutoGen.py packet generator |
| Qt | 6.12.0 rev3 macOS arm64 | O3DE's standalone third-party package, exact Widgets, Gui, Core, Svg, SvgWidgets, Xml and test-only Test |
| Lua | 5.1.5, 5.2.4, 5.3.6 and 5.4.9 | [Official source archives](https://www.lua.org/ftp/), built with `LUA_USE_POSIX` and `LUA_USE_DLOPEN` |
| Lua | 5.5.1 | lua/lua release tag, `onelua.c` with MAKE_LIB and LUA_USE_MACOSX |
| mimalloc | 3.7.2 | microsoft/mimalloc release tag, compiled with the imported source list |
| RapidJSON | `24b5e7a8b27f42fa16b96fc70aade9106cf7102f` | Tencent/rapidjson headers |
| CityHash and RapidXML | 1.1.1 and 1.13 | Already present under Code/3rdParty |

CMake downloads only the Qt, Lua, mimalloc and RapidJSON archives. The URL, SHA-256 and platform pins are in [Dependencies.cmake](../cmake/Dependencies.cmake). CMake verifies TLS and checks hashes on download and extraction. The ignored `.deps` directory caches the archives. To prepopulate a fresh build without network access, install the Python requirements ahead of time and pass `-DLUAIDE_DOWNLOADS=/absolute/path/to/cache`. Keep all eight archive basenames, including `lua-5.1.5.tar.gz`, `lua-5.2.4.tar.gz`, `lua-5.3.6.tar.gz`, `lua-5.4.9.tar.gz` and `v5.5.1.tar.gz`. A hash failure warrants checking the archive and pin before replacing a cache file.

CMake discovers the active Python interpreter. If an old cache points at a Python without Jinja2, configure again with `-DPython3_EXECUTABLE="$PWD/.venv/bin/python3"`. A new build directory is useful after changing the toolchain. There are no required application environment variables.

* `-DBUILD_TESTING=OFF` omits the test executable, native test module and verification target.
* `-DLUAIDE_LINK_MAPS=ON` enables the two Apple linker maps used in the [dependency audit](dependency-analysis.md).
* CMake Release uses optimized native code with the AZ profile feature switches necessary for script debugging. The normal game-release switches disable those facilities.

## Distribute the app

```sh
cmake --build build --target verify_package
(cd dist && shasum -a 256 -c LuaIDE-1.0.0-macOS-arm64.zip.sha256)
```

The `verify_package` target builds a fresh ZIP, unpacks it and runs the [package tests](testing.md). For packaging without launching a GUI, build the `package_macos` target instead. Both targets write `dist/LuaIDE-1.0.0-macOS-arm64.zip` and a matching SHA-256 file. Each packaging run replaces these outputs.

[package_macos.py](../scripts/package_macos.py) stages the original icon, editor, five runners, six Qt frameworks and six plugins. It fixes the run paths, writes qt.conf, copies [notices](../THIRD_PARTY_NOTICES.md), signs the nested components and app ad hoc, validates links and load commands and archives the release with ditto. The extracted directory includes the app, examples and a [quick start](quick-start.md). All runners are in `LuaIDE.app/Contents/MacOS`.

The archive has no Developer ID signature or Apple notarization. macOS can restrict an app downloaded from the internet. The ZIP checksum is specific to one build. Toolchain changes, signatures, paths and timestamps can change the resulting bytes. See [verification](testing.md) for a clean build from a Git snapshot.
