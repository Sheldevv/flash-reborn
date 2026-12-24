# Flash: Reborn Architecture

Status: current as of milestone 0.1. This document describes the code that exists in this
repository. [ROADMAP.md](ROADMAP.md) lists what is implemented, partial, planned, or
unsupported, with the verification done for each item.

## 1. Goals and constraints

- Flash: Reborn is a native desktop authoring tool (Studio) with a framework-independent
  document model, a scripting layer, an exporter, and a HaxeFlixel player runtime.
- The document model is plain C++23 with no Qt, Haxe, or HaxeFlixel dependency.
- Studio uses Qt 6 Widgets. Xmake is the only native build system.
- HaxeFlixel is the default runtime. Haxe builds stay in their own Haxe/Lime pipeline.
- Scripting languages (Haxe now; Luau planned) and visual scripting drive one runtime API.
- Visual scripting editors are separate UIs that compile to one Script IR.

## 2. Targets and dependencies

```text
                 +-----------------------------------+
                 |              fbr_studio           |
                 |  Qt 6 Widgets app (src/studio)    |
                 +-----------------------------------+
                   |      |        |        |      |
            +------+  +---+----+ +-+------+ +-+----+ +------------+
            |fbr_qt|  |fbr_    | |fbr_    | |fbr_ | |fbr_plugins |
            |QtCan |  |runtime | |export  | |scrip| |manifests,  |
            |vas   |  |IrExec  | |Haxe,   | |ting | |native load |
            +------+  +---+----+ |fbrpkg  | +-+----+ +------------+
                          |      +---+----+   |
                    +-----+----------+--------+-----+
                    |        fbr_animation          |
                    |        fbr_renderer           |
                    +---------------+---------------+
                                    |
               fbr_core ---- fbr_document
               (Json, ZIP,   (Project, Scene, Layer, FrameSpan,
                undo, files,  Object, Symbol, Asset, Script,
                types, ids)   VisualScript, ObjectFactory, ProjectIO)
                                    |
                    runtime/haxe  (HaxeFlixel player, own Lime build)
                    runtime/luau  (Luau export folder, execution planned)
                    plugins/      (native plugins with plugin.json manifests)
```

Actual Xmake targets: `fbr_core`, `fbr_document`, `fbr_animation`, `fbr_renderer`,
`fbr_scripting`, `fbr_runtime`, `fbr_export`, `fbr_plugins`, `fbr_qt`, `fbr_studio`,
`fbr_example_plugin`, and the optional test targets `test_core`, `test_scripting`,
`test_plugins`, `test_export`.

Dependency rules:

- `fbr_core` depends only on the C++ standard library.
- `fbr_document` depends on `fbr_core` only. It does not know Qt, Haxe, or HaxeFlixel.
- `fbr_animation`, `fbr_renderer`, `fbr_scripting`, `fbr_runtime`, `fbr_export` build on
  the document/core libraries and have no Qt dependency. `fbr_plugins` only needs the
  system dynamic loader.
- `fbr_qt` is the QPainter `Canvas` backend and depends on Qt Gui.
- `fbr_studio` is the only target that depends on Qt Widgets.
- Tests link the same libraries as the application (or compile the same sources).

## 3. Core (`include/flashreborn/core`, `src/core`)

| File | Responsibility |
| --- | --- |
| `Json.h/.cpp` | Self-contained JSON value, parser, and serializer |
| `Types.h/.cpp` | `Color`, `Point`, `Rect`, `Transform`, interpolation helpers |
| `CommandStack.h/.cpp` | Undo/redo stack and `TransactionHistory` (snapshot transactions) |
| `FileUtil.h/.cpp` | File helpers, atomic writes with `.bak` backup, safe relative paths, user data dirs |
| `Zip.h/.cpp` | Minimal stored-entry ZIP reader/writer with CRC32 for `.fbrpkg` |
| `Uuid.h/.cpp` | Short unique ids for documents, objects, layers, symbols, scenes |

### Undo/redo design

There is one undo system for the whole editor. Panels never keep their own history.
`TransactionHistory` wraps document edits:

1. `DocumentController::beginEdit(label, mergeKey)` captures a JSON snapshot of the project.
2. The panel or tool mutates the project.
3. `endEdit()` captures the new snapshot and pushes one `Command` on the shared
   `CommandStack`. Nested edits become one grouped command.
4. Commands with the same non-empty `mergeKey` that arrive within a short window merge
   into the previous command (used for spin boxes and continuous drags).

Undo and redo restore a snapshot. This is simple and reliable for typical project sizes;
inverse commands can replace it later behind the same `CommandStack`.

## 4. Document model (`include/flashreborn/document`, `src/document`)

```text
Project
 ├─ meta, frameRate, runtime config, export config
 ├─ scenes[]         Scene { id, name, width, height, background, layers[], guides[], scriptId }
 │    └─ layers[]    Layer { id, name, visible, locked, spans[] }   (layers[0] is top)
 │         └─ spans[]  FrameSpan { start, length, label, objects[], tween }
 │              └─ objects[]  Object (Shape | Text | Bitmap | Instance | Group)
 ├─ symbols[]        Symbol { id, name, type (Graphic | MovieClip | Button), layers[] }
 ├─ assets[]         Asset { id, name, type, path, width, height, duration }
 ├─ scripts[]        ScriptFile { Haxe | Luau source, targetObjectId, sceneId }
 ├─ visualScripts[]  VisualScript (EventSheet | Blocks | Nodes)
 └─ export config    ExportTarget[] + defaultTargetId
```

- **Frame spans, not frame arrays.** A layer is a list of contiguous `FrameSpan`s; every
  span starts with a keyframe and owns its objects. A tween lives on a span and
  interpolates toward the next span's keyframe, matching objects by id.
- **Vector geometry.** Shapes store sub-paths made of anchor nodes with optional cubic
  Bezier handles. Text, bitmap, instance and group objects are separate object types.
- **Transforms.** `Transform {x, y, rotation, scaleX, scaleY, alpha}`; world transform
  applies translate × rotate × scale, with the parent transform for group children.
  Factory-created shapes are normalized so local `(0,0)` is near the object's center.
- **Symbols are self-contained** with their own layers. Button symbols use frames 0–3 as
  Up / Over / Down / Disabled.
- **Scripts are project resources**: Haxe/Luau scripts, visual scripts, optional target
  object and scene scope.

Files: `Document.h/.cpp` (model, helpers, `makeDefaultProject`), `Geometry.h/.cpp`
(bounds, transforms, flattening, hit testing), `ObjectFactory.h/.cpp`, `TimelineOps.h/.cpp`
(frame/layer editing on `std::vector<Layer>` shared by scenes and symbols), `ProjectIO.h/.cpp`
(JSON conversion, validation, migration, load/save/backup/autosave, packaging). Details:
[PROJECT_FORMAT.md](PROJECT_FORMAT.md).

## 5. Animation and rendering

- `fbr_animation`: `Easing` (named easings + custom cubic-bezier), `TimelineEval` (frame
  lookup and tween interpolation for transforms, alpha, colors, stroke width, font size),
  `Playback` (play/stop/loop state with frame-rate independent timing).
- `fbr_renderer`: `Canvas` (backend-neutral drawing: save/restore, transforms, cubic
  paths, fills/strokes, text, images, clipping, opacity) and `SceneRenderer` (walks
  scenes/symbols at a frame, applies tweens, draws through a `Canvas`).
- `fbr_qt`: `QtCanvas` implements `Canvas` with `QPainter`.
- Studio's `StageView` draws the scene through `SceneRenderer` + `QtCanvas`, then draws
  editor overlays (rulers, guides, grid, selection handles, marquee, path nodes) directly
  with `QPainter`. A future GPU backend only replaces `Canvas`.

## 6. Studio (`src/studio`)

| File | Responsibility |
| --- | --- |
| `main.cpp` | Entry point; `--demo`, `--theme`, `--project`, `--panel`, `--screenshot` |
| `MainWindow.h/.cpp` | Menus (File, Edit, View, Insert, Modify, Arrange, Control, Debug, Window, Help), toolbar, docks, themes, workspaces, autosave/recovery, export dialogs, demo project |
| `DocumentController.h/.cpp` | Owns `Project`, edit target (scene or symbol), frame, selection, `TransactionHistory`, playback state, image cache, asset import |
| `StageView.h/.cpp` | Stage rendering, zoom/pan, rulers, grid, guides, snapping, 15 tools, selection handles, subselection, grouping, align, z-order, clipboard, drag-and-drop |
| `TimelineWidget.h/.cpp` | Custom-painted playback strip, layer list and frame grid, layer/frame operations, context menu, zoom/scroll |
| `Panels.h/.cpp` | `ToolsPanel` (tools + drawing/stage view options), `PropertiesPanel` (context forms), `ConsolePanel` |
| `LibraryPanel.cpp` | Assets + symbols list, search, preview, import, rename/delete/replace, drag to Stage, new symbol, missing warnings |
| `ScenesPanel.cpp` | Scene list, add/duplicate/rename/delete/reorder/set entry, symbol editing back button |
| `VisualScriptPanel.h/.cpp` | `EventSheetEditor`, `BlockEditor`, `NodeGraphView`, `NodeEditor`, `VisualScriptPanel` |
| `ScriptEditorPanel.h/.cpp` | Haxe/Luau source editor with syntax highlighting and templates |
| `PluginDialog.h/.cpp` | Plugin table, load/unload/rescan, command runner |
| `Theme.h/.cpp` | Fusion style, dark/light palettes, embedded QSS, optional `resources/themes/<mode>.qss` |

Layout: Stage is the central widget; Timeline, Console, Visual Scripting and Scripts are
tabbed bottom docks; Tools and Scenes are split on the left; Properties and Library are
split on the right. Docks are movable, floatable and closable; workspaces save/restore
`QMainWindow` state via `QSettings`.

Panels that rebuild their contents from document state use zero-delay coalesced timers
(`QTimer` 0 ms) to avoid rebuilding a widget synchronously while it emits a signal.
Stage and Timeline repaint on `DocumentController` signals.

Not yet present: a `src/tools` Tool class hierarchy (tools are methods in `StageView`), a
`PreviewManager`/`ExportManager` background job system, and a project simulator inside
Studio.

## 7. Scripting and runtime

- `include/flashreborn/runtime/RuntimeApi.h`: language-independent runtime API (variables,
  objects, scenes/timelines, audio, events, input, collision/picking, logging, timing)
  and `Value` (Number/Bool/String).
- `fbr_scripting`: Script IR (`ScriptIr.h/.cpp`), shared expression parser
  (`ExpressionParser.cpp`), three visual compilers (`EventSheetCompiler.cpp`,
  `BlockCompiler.cpp`, `NodeRegistry.cpp` + node compiler), conversion helpers
  (`Conversions.cpp`), validator. Details: [VISUAL_SCRIPTING.md](VISUAL_SCRIPTING.md).
- `fbr_runtime`: `IrExecutor` executes a compiled `ScriptProgram` against any `RuntimeApi`
  (start/update, handlers, timers, messages, functions, loops, built-ins, error
  collection). There is no `DocumentConverter` class: the Haxe runtime parses
  `project.fbr` directly.
- `runtime/haxe`: HaxeFlixel backend. `Types.ProjectData.parse` reads the project JSON;
  `RuntimeBoot` loads the embedded project; `Runtime`/`RuntimeWorld` implement the runtime
  API on HaxeFlixel; `ScriptHost` registers and dispatches Haxe scripts generated by the
  exporter; `LuauHost` reports that Luau is unavailable. Haxe scripts are compiled with the
  runtime. Details and verification status: [RUNTIME.md](RUNTIME.md),
  [SCRIPTING.md](SCRIPTING.md).

Current runtime gaps: the Haxe player does not execute visual-script IR yet, Luau
execution through hxluau is planned, and the Haxe player was verified by build only (not
run in a browser).

## 8. Exporting

- `include/flashreborn/export/Exporter.h` + `src/export/Exporters.cpp`: `Exporter` interface,
  `ExporterRegistry`, `exportProject`, `findRuntimeTemplate`, `safeFileStem`.
- `haxe-flixel` exporter: copies the runtime template, rewrites `Project.xml`, embeds
  `project.fbr` and assets, writes Haxe scripts and the generated `ScriptRegistry.hx`,
  copies Luau scripts and runtime folders, validates visual scripts, and optionally runs
  `lime build` with output captured in `build.log`.
- `fbrpkg` exporter: builds a ZIP package with `manifest.json`, `project.fbr` and assets.
- Studio runs exports synchronously from a dialog and logs to the Console. Background
  jobs are planned. Details: [EXPORTING.md](EXPORTING.md).

## 9. Plugins

- `include/flashreborn/plugins/PluginApi.h`: versioned C ABI (struct sizes + API version 1)
  for native plugins: info/lifecycle callbacks, host logging, command registration, host
  version.
- `include/flashreborn/plugins/PluginManager.h` + `src/plugins/PluginManager.cpp`:
  manifest-driven discovery, search paths, enable/disable state, `dlopen`/`LoadLibrary`
  loading, command invocation, status/error reporting, logging callback.
- `plugins/example_plugin/`: reference plugin (`plugin.json` + source) built as
  `fbr_example_plugin`.
- Manifest format, permissions, ABI contract and limits: [PLUGINS.md](PLUGINS.md).
  Permissions are displayed, not enforced or sandboxed; importer/exporter/tool/menu
  extension points are planned.

## 10. Importing

- Studio's `DocumentController::importAsset` copies image/audio/font files into
  `<stem>.assets/<subfolder>/` and creates asset records (images measured with
  `QImageReader`).
- SVG is imported as an image asset; tracing SVG into vector paths is planned.
- The Library dock can drag assets onto the Stage to create bitmap objects.

## 11. Cross-platform notes

- Core and document code use `std::filesystem` and have no platform `#ifdef`s.
- Platform-specific code is isolated in `FileUtil` (user data dirs) and `PluginManager`
  (dynamic loading). `PluginApi.h` defines `FBR_PLUGIN_EXPORT` (`__declspec(dllexport)` on
  Windows, default visibility on GCC/clang) for the plugin entry point; only the Linux
  build was tested.
- Xmake targets each desktop platform; only Linux x86_64 was built and tested here. See
  [BUILDING.md](BUILDING.md) for verified and unverified platforms.
