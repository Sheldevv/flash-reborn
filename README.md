# Flash: Reborn

[![Build and Release](https://github.com/Sheldevv/flash-reborn/actions/workflows/build.yml/badge.svg)](https://github.com/Sheldevv/flash-reborn/actions/workflows/build.yml)
[![Releases](https://img.shields.io/github/v/release/Sheldevv/flash-reborn)](https://github.com/Sheldevv/flash-reborn/releases)

Flash: Reborn is a 2D animation and interactive content authoring tool: a native desktop
**Studio** (C++23 + Qt 6 Widgets), a framework-independent document model, a visual
scripting system that compiles to one shared Script IR, an exporter, and a **HaxeFlixel**
player runtime.

![Flash: Reborn Studio (dark theme)](docs/images/studio-dark.png)

## Status (milestone 0.1)

The project is a working vertical slice, not a finished product. The exact status of each
area is in [docs/ROADMAP.md](docs/ROADMAP.md). Summary:

| Area | Status | Notes |
| --- | --- | --- |
| Document model, `.fbr` JSON, `.assets` folder, validation, migration, atomic save, backups, autosave, recovery | Implemented | Covered by `test_core` |
| `.fbrpkg` packaging and unpacking | Implemented | ZIP container with manifest + project + assets |
| Timeline evaluation (motion tweens, easing, custom curves), playback clock | Implemented | Covered by `test_core` |
| Script IR, event sheet / blocks / nodes compilers, conversions, C++ IR executor | Implemented | Covered by `test_scripting` |
| Studio (Stage, Timeline, Tools, Properties, Library, Scenes, Console, Visual Scripting, Scripts, themes, workspaces) | Implemented, partially verified | Compiles; launched headless to capture the screenshots in `docs/images`; interactive editing was not exercised by hand in a desktop session |
| Haxe script runtime (HaxeFlixel) | Implemented, partially verified | HTML5 runtime builds and an exported project with a generated script registry builds; the player was **not** run in a browser/simulator |
| Visual scripts at runtime | Partial | Executed by the C++ `IrExecutor` (tested); the Haxe player only validates them during export and does not execute them yet |
| Luau | Partial / planned | Stored, edited, exported; execution through hxluau is **not** implemented (runtime logs a clear message) |
| Exporters | Haxe/Lime generation implemented | Web/HTML5 export built end-to-end in a test; native target builds are generated but untested |
| Native plugins | Implemented (core) | Versioned C ABI, manifest scan, load/unload, commands, permissions display; example plugin tested. Importers/exporters/tools as plugin extension points are planned |

## Stack

- **Native:** C++23, Qt 6 Widgets (6.8.3 used), Xmake.
- **Document model:** plain C++ (no Qt, no Haxe, no HaxeFlixel).
- **Runtime:** Haxe 4.3.7 + Lime 8.3.2 + OpenFL 9.5.2 + HaxeFlixel 6.2.1.
- **Scripting:** Haxe, Luau (via hxluau, planned execution), visual scripting (event
  sheets, blocks, node graphs) through a shared IR.

## Repository layout

```text
include/flashreborn/   Public headers (core, document, animation, renderer, scripting,
                       runtime, export, plugins)
src/core/              JSON, ZIP, file helpers, undo stack, ids, types
src/document/          Project model, timeline ops, geometry/object factory, project I/O
src/animation/         Easing, timeline evaluation, playback
src/renderer/          Canvas interface, SceneRenderer, QtCanvas (QPainter)
src/scripting/         Script IR, expression parser, three visual compilers, conversions
src/runtime/           IrExecutor (runs the IR against RuntimeApi)
src/export/            Haxe/Lime and .fbrpkg exporters
src/plugins/           PluginManager (manifest discovery, native loading)
src/cli/               Command line tool (fbr_cli): validate, export, package
src/studio/            Qt 6 Widgets application (flashreborn-studio)
runtime/haxe/          HaxeFlixel player template (own Haxe/Lime pipeline)
runtime/luau/          Luau export folder (execution planned)
runtime/shared/        Shared runtime placeholder
plugins/example_plugin Reference native plugin (manifest + C++ source)
resources/themes/      dark.qss and light.qss (loaded by Studio when present)
examples/              Seven example projects + generator (make_examples.cpp)
tests/unit/            test_core, test_scripting, test_plugins, test_export
docs/                  Architecture, building, formats, scripting, exporting, roadmap
.github/workflows/     GitHub Actions workflow (build all platforms, tests, web, release)
```

## Quick start (Linux, verified)

```bash
# 1. Configure and build the native Studio + libraries (needs Qt 6, Xmake, g++ with C++23)
xmake f -y -m debug --qt=/path/to/Qt/6.8.3/gcc_64
xmake -j2

# 2. Unit tests (build each test target separately)
for t in test_core test_scripting test_plugins test_export; do xmake -j2 "$t"; done
./build/linux/x86_64/debug/test_core
./build/linux/x86_64/debug/test_scripting
./build/linux/x86_64/debug/test_plugins
./build/linux/x86_64/debug/test_export

# 3. Start Studio (or capture the demo project headlessly)
./build/linux/x86_64/debug/fbr_studio --demo
QT_QPA_PLATFORM=offscreen ./build/linux/x86_64/debug/fbr_studio --demo --theme dark --screenshot /tmp/studio.png

# 4. Build the Haxe runtime template (HTML5)
cd runtime/haxe && haxelib run lime build html5

# 5. Export an example to web (optionally run the Lime build)
FBR_REAL_BUILD=1 ./build/linux/x86_64/debug/test_export

# 6. Or use the command line tool
./build/linux/x86_64/debug/fbr_cli validate examples/platformer.fbr
./build/linux/x86_64/debug/fbr_cli export examples/haxe_script.fbr --target web --out dist/web
./build/linux/x86_64/debug/fbr_cli package examples/platformer.fbr --out dist
```

The example plugin target `fbr_example_plugin` builds to
`plugins/example_plugin/libfbr_example_plugin.so` (next to its `plugin.json`).

Prebuilt downloads are attached to
[Releases](https://github.com/Sheldevv/flash-reborn/releases): Studio for Linux x86_64/arm64,
Windows x86_64 and macOS x86_64/arm64, plus the Haxe Script example exported as a static
HTML5 site. GitHub Actions builds them with `.github/workflows/build.yml`; see
[docs/BUILDING.md](docs/BUILDING.md) for the job list, artifact names and release rules.

## Features

- **Document:** `.fbr` JSON v1 + `<stem>.assets` folder, structural validation with issue
  paths, v0→v1 migration, atomic saves with `.bak` backup, autosave/recovery, `.fbrpkg`.
- **Studio:** stage in the center; Timeline under it; Tools + Scenes on the left;
  Properties + Library on the right; tabbed Timeline/Console/Visual Scripting/Scripts at the
  bottom; dark default theme and light theme; save/switch/reset workspaces; one shared
  undo/redo history.
- **Stage tools:** Select, Subselect, Transform, Hand, Zoom, Rectangle, Rounded Rectangle,
  Ellipse, Line, Pencil, Brush, Pen (Bezier), Text, Eyedropper, Eraser. Grid, rulers,
  guides, snapping, transform handles, rotation, grouping, alignment, z-order, clipboard,
  onion skin.
- **Timeline:** layers (visibility, lock, rename, reorder), keyframes, blank keyframes,
  spans, frame labels, insert/delete/copy/paste frames, playback and loop, onion skin,
  motion tweens with named easing and custom cubic-bezier curves, zoom and scrolling.
- **Library / Symbols / Scenes:** Graphic, MovieClip and Button symbols; asset import
  (images, audio, fonts as asset records), search, preview, drag to Stage, replace,
  delete, missing-asset warnings; scene add/duplicate/rename/delete/reorder/set entry and
  symbol editing mode.
- **Visual scripting:** Event Sheet, Blocks and Node Graph editors editing the same
  `VisualScript` resources, compile to the shared IR, and convert between kinds.
- **Scripts:** Haxe and Luau source editor with syntax highlighting and templates.
- **Plugins:** C ABI v1, JSON manifests, native load/unload, commands, permissions shown
  in Help → Plugins...

## Examples

`examples/` contains committed `.fbr` projects. `test_export` loads every example and
compiles all of their visual scripts.

| Example | Shows |
| --- | --- |
| `animation_basics.fbr` | Motion tweens, easing, rotation/alpha tweens, frame labels |
| `character_animation.fbr` | MovieClip symbol with 3 tweened keyframes |
| `interactive_button.fbr` | Button symbol (4 states) + event sheet on click/key |
| `platformer.fbr` | Two scenes, vector art, event sheet (movement, collision, messages) |
| `haxe_script.fbr` | Haxe script (`Spin.hx`) attached to an object |
| `luau_script.fbr` | Luau script resource and export path (execution planned) |
| `event_scripting.fbr` | Event sheet + block script in one project |

Rebuild them after model changes with `examples/make_examples.cpp` (command in the file).

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Building](docs/BUILDING.md)
- [Project format](docs/PROJECT_FORMAT.md)
- [Runtime](docs/RUNTIME.md)
- [Scripting](docs/SCRIPTING.md)
- [Visual scripting](docs/VISUAL_SCRIPTING.md)
- [Plugins](docs/PLUGINS.md)
- [Exporting](docs/EXPORTING.md)
- [Roadmap and status](docs/ROADMAP.md)

## Known limitations

- The Haxe player was verified by compilation only; it was not run in a browser.
- Visual scripts are not executed by the Haxe player yet.
- Luau execution is not implemented (hxluau is installed; the binding is planned).
- Native Lime targets (Windows, macOS, Linux desktop, Android, iOS) are generated but
  were not built here; only web/HTML5 was built.
- Locally, only the Linux x86_64 Studio was built and run (headless). The Linux arm64,
  Windows and macOS Studio builds are produced by GitHub Actions and were not run in a
  desktop session.
- Studio Export runs synchronously from the dialog (no background job queue).
- SVG files are imported as image assets; they are not converted into vector paths.
- Plugin permissions are displayed, not enforced or sandboxed.

## License

See [LICENSE](LICENSE).
