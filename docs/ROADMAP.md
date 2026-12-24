# Roadmap and status

Status labels: **Implemented**, **Partial**, **Planned**, **Unsupported**.

"Implemented" means code exists and the listed verification was done. Verification is
listed per item; anything not listed as verified was not exercised.

## Document and storage

| Feature | Status | Verification |
| --- | --- | --- |
| `.fbr` JSON v1 document format | Implemented | `test_core` round-trips; examples load |
| Separate `<stem>.assets` folder, safe relative asset paths | Implemented | `test_core`, `test_export` (package/unpack) |
| Structural validation with issue codes and JSON paths | Implemented | `test_core`, `test_export` (invalid entry scene) |
| Schema migration (v0 draft → v1) | Implemented | `test_core` migration tests |
| Atomic save, `.bak` backup, recovery from backup | Implemented | `test_core` backup tests |
| Autosave every 60 s and recovery prompt in Studio | Implemented | Save/recovery paths tested in core; Studio prompt not exercised interactively |
| `.fbrpkg` package and unpack | Implemented | `test_core`, `test_export` |
| Missing-asset detection | Implemented | Validation warnings; packaging treats missing files as errors |

## Animation and rendering

| Feature | Status | Verification |
| --- | --- | --- |
| Frame spans, keyframes, blank keyframes, labels, frame ops, copy/paste | Implemented | `test_core` TimelineOps tests |
| Motion tweens (transform, alpha, fill/stroke/text colors, stroke width, font size) | Implemented | `test_core` timeline evaluation tests |
| Named easings and custom cubic-bezier curves | Implemented | `test_core` easing tests |
| Playback clock (play/stop/loop, frame-rate independent) | Implemented | `test_core` playback tests |
| Vector paths (anchors + cubic handles), real shape objects | Implemented | `test_core` geometry tests; Studio drawing code |
| SceneRenderer through backend-neutral Canvas | Implemented | Used by Stage and Haxe runtime logic; rendering visually seen only via Studio offscreen screenshots |
| Onion skin | Implemented | Stage draws neighbouring frames; seen in code, not hand-tested |
| GPU backend | Planned | Only the QPainter canvas exists |

## Studio

| Feature | Status | Verification |
| --- | --- | --- |
| Qt 6 Widgets application with menus, toolbar, docks, status bar | Implemented | Builds; offscreen screenshots in `docs/images` |
| Default workspace: Stage center, Timeline under, Tools/Scenes left, Properties/Library right | Implemented | Offscreen screenshot |
| Dark default theme and light theme | Implemented | Offscreen screenshots of both |
| Workspace save/switch/reset | Implemented | Code present; not exercised interactively |
| Centralized snapshot undo/redo with merge keys | Implemented | Core `CommandStack`/`TransactionHistory` tested in `test_core`; panel usage not hand-tested |
| Stage tools: Select, Subselect, Transform, Hand, Zoom, Rect, RoundRect, Ellipse, Line, Pencil, Brush, Pen, Text, Eyedropper, Eraser | Implemented | Code present; only rendering verified via screenshot, tools were not hand-tested |
| Grid, rulers, guides, snapping, handles, rotation, grouping, align, z-order, clipboard | Implemented | Code present; not hand-tested |
| Timeline widget: layers, frames, keyframes, spans, labels, tween menu, playback strip, zoom/scroll | Implemented | Rendered in screenshots; interactions not hand-tested |
| Library: import (image/audio/font asset records), rename, delete, preview, search, drag to Stage, replace, missing warnings | Implemented | Code present; not hand-tested |
| Symbols: Graphic, MovieClip, Button; symbol editing mode | Implemented | Model + UI present; edited in Studio not hand-tested |
| Scenes: add, duplicate, rename, delete, reorder, set entry, switch | Implemented | Code present; not hand-tested |
| Properties panel (object, symbol, scene, project) | Implemented | Parameterised form in code; not hand-tested |
| Console panel | Implemented | Logs plugin load and Studio messages |
| Haxe/Luau script editor with syntax highlighting and templates | Implemented | Rendered in offscreen screenshot |
| Visual scripting panel (Event Sheet / Blocks / Nodes) | Implemented | Rendered in offscreen screenshot; compile button uses tested compiler library |
| Export dialog, validate, compile-all visual scripts | Implemented | Export uses tested exporter; dialog not hand-tested |
| Background export jobs with progress/cancel | Planned | Export currently runs synchronously in the dialog |
| SVG import as vector paths | Planned | SVG is imported as an image asset only |
| Component/asset library with folders | Partial | Flat asset list with search |

## Scripting and runtime

| Feature | Status | Verification |
| --- | --- | --- |
| Script IR, expression language, validator | Implemented | `test_scripting` |
| Event sheet → IR compiler | Implemented | `test_scripting` |
| Blocks → IR compiler | Implemented | `test_scripting` |
| Node graph → IR compiler + node registry | Implemented | `test_scripting` |
| Event sheet ↔ Blocks ↔ Nodes conversions | Implemented | `test_scripting` (including refusals) |
| C++ `IrExecutor` against `RuntimeApi` | Implemented | `test_scripting` (triggers, messages, timers, functions, errors) |
| Haxe runtime: project parsing, scene world, asset provider, shapes, tweens, symbols, input, sound, messages | Implemented | Haxe HTML5 build succeeds; **not run in a browser** |
| Haxe scripts in runtime (lifecycle, Script API, generated registry) | Implemented | Exported project with a Haxe script built for HTML5 in `test_export`; not executed |
| Visual script execution in Haxe runtime | Planned | Exporter validates visual scripts and logs a note; no IR interpreter in Haxe yet |
| Luau execution via hxluau | Planned | Luau scripts are stored, edited, exported; runtime logs that Luau is unavailable |
| Haxe runtime native (cpp) targets | Partial | cpp output path exists in Haxe runtime code; not built here |

## Exporting and plugins

| Feature | Status | Verification |
| --- | --- | --- |
| Haxe/Lime project generation (runtime copy, `Project.xml`, embedded project/assets, script registry, script files, Luau copy, visual script validation) | Implemented | `test_export` (no-build) |
| Real Lime HTML5 build from Studio export pipeline | Implemented | Executed once with `FBR_REAL_BUILD=1`; produced `index.html` + `FlashRebornPlayer.js` |
| Native Lime target builds (Windows, macOS, Linux, Android, iOS) | Partial | Targets are generated and mapped to Lime targets; builds were not run |
| `.fbrpkg` export | Implemented | `test_export` |
| Plugin C ABI v1, manifests, permissions listing, search paths | Implemented | `test_plugins` |
| Native plugin load/unload, lifecycle, command registration and invocation | Implemented | `test_plugins` loads the real example shared library |
| Plugin dialog in Studio (Help → Plugins...) | Implemented | Code present; not hand-tested |
| Plugin extension points for importers, exporters, tools, script functions, menus | Planned | ABI declares permissions; host only registers commands today |
| Permission enforcement / sandboxing | Unsupported | Permissions are declarative and shown in the UI |

## Next steps (suggested order)

1. Execute the Haxe player in a browser/simulator and verify scripts, input, sound and
   missing-asset logs; fix runtime issues found there.
2. Add an IR interpreter (or generate Haxe code) so visual scripts run in the Haxe player.
3. Wire hxluau for native (cpp) targets, exposing the `RuntimeApi` to Luau, and test on a
   native Lime target.
4. Exercise Studio interactions by hand (drawing tools, timeline editing, library drag,
   properties, export dialog) and fix usability issues.
5. Move exports to a background job with progress and cancel; test native Lime targets.
6. Expand plugin host services (menus, importers, exporters) and enforce declared
   permissions where feasible.
