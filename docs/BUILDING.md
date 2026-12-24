# Building Flash: Reborn

## Status

| Platform | Studio (native) | Haxe runtime (HTML5) | Notes |
| --- | --- | --- | --- |
| Linux x86_64 | **Verified locally** (GCC 13, Qt 6.8.3, Xmake 2.9.9, debug and release) | **Verified locally** (`lime build html5`) | Also verified: exporter and `fbr_cli` running a real HTML5 build. Built in CI on `ubuntu-24.04` (`linux_gcc_64` Qt kit) |
| Linux arm64 | CI build only (`ubuntu-24.04-arm`, Qt `linux_gcc_arm64` kit) | Not built in CI | Not compiled on an arm64 machine in this workspace; Xmake is built from source in CI (no Linux arm64 release binary) |
| Windows x86_64 | CI build only (`windows-2022`, MSVC 2022, Qt `win64_msvc2022_64`) | Not built in CI | Not compiled on Windows in this workspace |
| macOS x86_64 / arm64 | CI build only (`macos-15-intel` / `macos-15`, Qt `clang_64`) | Not built in CI | Not compiled on macOS in this workspace |

The CI columns describe `.github/workflows/build.yml`; whether a CI run passed is visible on
the repository's Actions page.

## Prerequisites

- C++23 compiler (GCC 13+ verified; clang and MSVC supported by the build script).
- [Xmake](https://xmake.io) 2.9+.
- Qt 6 with the Widgets module (6.8.3 used; pass its prefix through `--qt=`).
- Haxe 4.3+ with Lime, OpenFL, HaxeFlixel (`flixel`), and (for future Luau work) hxluau
  and hxcpp installed through `haxelib`.
- A C++ linker can load plugins built as shared libraries; no extra dependency is needed
  beyond the system dynamic loader (`dl` on Linux).

## Native build (Xmake)

Run from the repository root.

```bash
# Debug build (default targets: libraries, example plugin, Studio)
xmake f -y -m debug --qt=/path/to/Qt/6.8.3/gcc_64
xmake -j2

# Release build
xmake f -y -m release --qt=/path/to/Qt/6.8.3/gcc_64
xmake -j2
```

`--qt=` accepts the Qt kit directory that contains `lib/cmake`. On Windows use a
forward-slash path, for example `--qt=C:/Qt/6.8.3/msvc2022_64`.

Targets:

| Target | Kind | Output |
| --- | --- | --- |
| `fbr_core`, `fbr_document`, `fbr_animation`, `fbr_renderer`, `fbr_scripting`, `fbr_runtime`, `fbr_export`, `fbr_plugins`, `fbr_qt` | static libraries | `build/<platform>/<arch>/<mode>/` |
| `fbr_studio` | Qt Widgets app | `build/linux/x86_64/debug/fbr_studio` (`.app` bundle on macOS, `.exe` on Windows) |
| `fbr_cli` | console app | `build/linux/x86_64/debug/fbr_cli` |
| `fbr_example_plugin` | shared library | `plugins/example_plugin/libfbr_example_plugin.so` (`fbr_example_plugin.dll` / `.dylib` on other systems) |
| `test_core`, `test_scripting`, `test_plugins`, `test_export` | test binaries (`set_default(false)`) | build explicitly with `xmake -j2 <target>` |

Test targets use the small header-only harness in `tests/framework/TestHarness.h`.

### Running tests

```bash
for t in test_core test_scripting test_plugins test_export; do xmake -j2 "$t"; done
./build/linux/x86_64/debug/test_core        # 27 tests
./build/linux/x86_64/debug/test_scripting   # 22 tests
./build/linux/x86_64/debug/test_plugins     # 4 tests (loads the example plugin)
./build/linux/x86_64/debug/test_export      # 5 tests
```

Build test targets one at a time; passing several target names to one `xmake` command is
not supported.

Run tests from the repository root. `test_plugins` looks for `plugins/` (override with
`FBR_PLUGINS_DIR`); `test_export` looks for `runtime/haxe` (override with
`FBR_RUNTIME_DIR`) and validates `examples/`.

`test_export` includes an opt-in real Lime build:

```bash
FBR_REAL_BUILD=1 ./build/linux/x86_64/debug/test_export
```

With `FBR_REAL_BUILD` set, the exporter test runs `haxelib run lime build html5` in a
temporary folder (~30 s) and checks that `index.html` and `FlashRebornPlayer.js` exist.
`haxelib`, `lime` and `flixel` must be on `PATH`/in the Haxelib repository.

### Command line (`fbr_cli`)

`fbr_cli` validates projects, exports targets (including running the Lime build) and writes
`.fbrpkg` packages without starting Studio. Run it from the repository root so it can find
`runtime/haxe` (or pass `--runtime <dir>`).

```bash
fbr_cli validate examples/platformer.fbr
fbr_cli export examples/haxe_script.fbr --target web --out dist/web
fbr_cli export examples/haxe_script.fbr --target web --out dist/web --no-build
fbr_cli export examples/platformer.fbr --target linux-x86_64 --out dist/native
fbr_cli package examples/platformer.fbr --out dist
```

Options: `--target <id>` (a target id from the project, `web`, `linux-x86_64`,
`windows-x86_64`, `macos-arm64`, ..., or `fbrpkg`; default is the project's
`exportConfig.defaultTargetId`), `--out <dir>` (default: `<project folder>/dist` for export,
the project folder for package), `--no-build` (generate the Haxe/Lime project only),
`--runtime <dir>` (override the runtime template). Exit code is 0 on success, non-zero on
failure.

### Running Studio

```bash
./build/linux/x86_64/debug/fbr_studio                  # empty workspace
./build/linux/x86_64/debug/fbr_studio --demo           # built-in demo project
./build/linux/x86_64/debug/fbr_studio examples/platformer.fbr
./build/linux/x86_64/debug/fbr_studio --theme light --demo
./build/linux/x86_64/debug/fbr_studio --demo --panel visualDock
```

Options: `--demo`, `--theme dark|light`, `--project path.fbr`, `--panel <dockObjectName>`
(one of `toolsDock`, `scenesDock`, `propertiesDock`, `libraryDock`, `timelineDock`,
`consoleDock`, `visualDock`, `scriptsDock`), `--screenshot out.png`.

Headless smoke run / screenshot (no X server):

```bash
QT_QPA_PLATFORM=offscreen \
QT_QPA_PLATFORM_PLUGIN_PATH=/path/to/Qt/6.8.3/gcc_64/plugins/platforms \
./build/linux/x86_64/debug/fbr_studio --demo --theme dark --screenshot /tmp/studio.png
```

Studio loads themes from `$FBR_THEME_DIR/<mode>.qss`, then `./resources/themes/<mode>.qss`,
then `<appDir>/resources/themes/<mode>.qss`, and falls back to the embedded QSS in
`src/studio/Theme.cpp`.

## Haxe runtime (Lime)

The runtime template in `runtime/haxe` is a separate Haxe/Lime project and is not built by
Xmake.

```bash
cd runtime/haxe
haxelib run lime build html5
# output: runtime/haxe/bin/html5/bin/index.html and FlashRebornPlayer.js
```

Requirements: `haxelib install lime`, `haxelib install openfl`, `haxelib install flixel`
(versions tested: Lime 8.3.2, OpenFL 9.5.2, HaxeFlixel 6.2.1, Haxe 4.3.7). hxluau 1.0.0 and
hxcpp 4.3.2 were installed during the audit; the current runtime does not reference them
(see `docs/RUNTIME.md` for Luau status).

The runtime template is copied into exports by the Studio exporter. It has no assets of
its own; an exported project embeds `assets/project/project.fbr` and
`assets/project/assets/...`.

## GitHub Actions (`.github/workflows/build.yml`)

The workflow runs on every branch push and pull request, and creates a GitHub release when
all build jobs succeed on `main`, on `v*` tags, on manual dispatch, or on a branch commit
whose message contains `[release]`. The release tag is the pushed tag or `v0.1.0`
(`PROJECT_VERSION` in the workflow); an existing release with that tag is left unchanged.

| Job | Runner | What it does | Artifact |
| --- | --- | --- | --- |
| `linux-x86_64` | `ubuntu-24.04` | Qt 6.8.3 `linux_gcc_64`, Xmake 2.9.9, Haxe 4.3.7 + Lime/OpenFL/HaxeFlixel; release build; all four tests (with `FBR_REAL_BUILD=1`); headless Studio screenshot; `fbr_cli export examples/haxe_script.fbr --target web` | `flashreborn-studio-linux-x86_64.tar.gz`, `flashreborn-web-html5.zip` |
| `linux-arm64` | `ubuntu-24.04-arm` | Qt 6.8.3 `linux_gcc_arm64`; Xmake 2.9.9 built from source; release build; all four tests | `flashreborn-studio-linux-arm64.tar.gz` |
| `windows-x86_64` | `windows-2022` | Qt 6.8.3 `win64_msvc2022_64`, MSVC; release build; tests; `windeployqt` | `flashreborn-studio-windows-x86_64.zip` |
| `macos` (matrix) | `macos-15-intel` (x86_64), `macos-15` (arm64) | Qt 6.8.3 `clang_64`; release build; tests; `macdeployqt` | `flashreborn-studio-macos-x86_64.zip`, `flashreborn-studio-macos-arm64.zip` |
| `release` | `ubuntu-24.04` | Downloads all artifacts and creates the GitHub release with `softprops/action-gh-release@v2` if the tag does not exist yet | six assets above |

The Linux Studio archives contain the binary, `resources/`, `README.md`, `LICENSE` and a
`RUN.txt`. They need a Qt 6 runtime with the xcb platform plugin (for example
`sudo apt-get install libqt6widgets6 libqt6core6 libxcb-cursor0 libxkbcommon-x11-0 libgl1`
on Ubuntu 24.04). Windows and macOS packages include their Qt libraries. The web archive
contains the static `index.html`, `FlashRebornPlayer.js`, `flixel/`, `lib/`, `manifest/`
and `assets/` output; unzip it and serve it over HTTP.

The workflow uses only the default `GITHUB_TOKEN` (`contents: write` in the release job); no
extra secrets are required. Native Lime targets (Windows, macOS, Linux desktop, Android,
iOS) are generated by the exporter but are not built in CI.

## Environment used for verification

The audit and build were done on Ubuntu 24.04 (x86_64) without root. Qt 6.8.3, Haxe, Neko,
Lime/OpenFL/HaxeFlixel/hxluau/hxcpp and Xmake were installed in user space. Commands in
this session sourced an environment file that provided:

```text
PATH                haxe, haxelib, neko, xmake
LD_LIBRARY_PATH     Qt libs and Neko runtime
QT_ROOT             /path/to/Qt/6.8.3/gcc_64
HAXELIB_PATH, NEKOPATH, HAXE_STD_PATH
FONTCONFIG_FILE     fontconfig file for headless Qt text rendering
```

For headless Qt runs: `QT_QPA_PLATFORM=offscreen` and
`QT_QPA_PLATFORM_PLUGIN_PATH=$QT_ROOT/plugins/platforms`.

## Notes

- The build warns about nothing on the verified configuration; `-Wall -Wextra
  -Wno-unused-parameter` are enabled for project targets.
- `test_export` and the plugin test use paths relative to the current directory; run them
  from the repository root.
- Build outputs are ignored by `.gitignore` (`build/`, `*.so`, `runtime/haxe/bin/`).
