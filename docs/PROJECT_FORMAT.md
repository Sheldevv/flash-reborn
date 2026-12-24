# Project format (`.fbr`)

Status: **Implemented** (schema version 1). The format is plain JSON and does not depend on
Qt, Haxe, or HaxeFlixel. Serialization code: `src/document/ProjectIO.cpp`; model:
`include/flashreborn/document/Document.h`.

## Files on disk

```text
MyMovie.fbr                 project document (UTF-8 JSON)
MyMovie.assets/             asset folder, next to the project file
  images/hero.png           paths are relative, '/'-separated, no "..", no drive letters
  audio/click.wav
  fonts/...
```

- `assetRootFor("dir/MyMovie.fbr")` → `dir/MyMovie.assets`.
- `saveProject` writes JSON atomically: write `MyMovie.fbr.tmp`, copy the existing file to
  `MyMovie.fbr.bak`, then rename the temp file over the project file.
- `loadProject` reads the project; if it cannot be loaded (missing/corrupt/unparsable), it
  tries `MyMovie.fbr.bak` and returns `loadedFromBackup = true` with a warning issue.
- Autosave path: `MyMovie.autosave.fbr` in the same folder. Studio autosaves every 60 s
  while the project is modified and saved to disk, and when closing. On open, if the
  autosave is newer than the project file, Studio asks whether to recover it.
- `MyMovie.fbr.bak` can be out of date by one save by design (it holds the previous good
  file).

## Top-level structure

```json
{
  "format": "flashreborn",
  "schemaVersion": 1,
  "meta": {
    "id": "proj_be760e18",
    "name": "Haxe Script",
    "author": "",
    "description": "",
    "createdAt": "2026-12-24T03:01:56Z",
    "modifiedAt": "2026-12-24T03:01:56Z"
  },
  "frameRate": 24,
  "runtime": {
    "backend": "haxe-flixel",
    "entrySceneId": "scene_eb6bc67c",
    "viewportWidth": 0,
    "viewportHeight": 0,
    "windowTitle": ""
  },
  "export": {
    "defaultTargetId": "linux-x86_64",
    "targets": [
      { "id": "web", "name": "Web (HTML5)", "platform": "web",
        "architecture": "any", "enabled": true, "settings": {} }
    ]
  },
  "scenes": [...],
  "symbols": [...],
  "assets": [...],
  "scripts": [...],
  "visualScripts": [...]
}
```

- `viewportWidth`/`viewportHeight` of 0 mean "use the entry scene size".
- Default targets created by `makeDefaultProject`: `windows-x86_64`, `linux-x86_64`,
  `linux-aarch64`, `macos-x86_64`, `macos-arm64`, `web`, `android-arm64` (disabled),
  `ios-arm64` (disabled). Default target id: `linux-x86_64`.
- Default frame rate: 24.

## Scenes and symbols

```json
{
  "id": "scene_...", "name": "Main", "width": 800, "height": 480,
  "background": "#101826", "scriptId": "",
  "guides": [ { "vertical": true, "position": 100 } ],
  "layers": [ ... ]
}
```

Symbols use the same `layers` structure plus `id`, `name`, `type`
(`"graphic"`, `"movieClip"`, `"button"`), `width`, `height`.

- A **scene** has layers, guides, a background and an optional scene `scriptId`.
- A **Graphic** symbol plays its timeline in step with the parent timeline.
- A **MovieClip** symbol keeps its own timeline and loops/plays independently.
- A **Button** symbol uses frames 0–3 of its timeline as Up / Over / Down / Disabled.

## Layers, frame spans and tweens

```json
{
  "id": "layer_...", "name": "Hero", "visible": true, "locked": false,
  "spans": [
    {
      "start": 0, "length": 12, "label": "launch",
      "tween": { "type": "motion", "easing": "easeInOut" },
      "objects": [ ... ]
    }
  ]
}
```

- `layers[0]` is the **top** layer (drawn last).
- Spans are contiguous, start at frame 0 in order, and each `length` is at least 1. A span
  starts with a keyframe and owns its `objects`.
- `label` is optional. Empty labels are omitted.
- `tween.type`: `"none"` or `"motion"`. `tween.easing`: `"linear"`, `"easeIn"`,
  `"easeOut"`, `"easeInOut"`, `"custom"`. For `"custom"`, `tween.curve` is
  `[x1, y1, x2, y2]` (normalized cubic-bezier control points).
- A motion tween on a span interpolates toward the **next span** in the same layer.
  Objects are matched by **id**; matching objects can differ in transform, alpha,
  fill/stroke color, stroke width and font size.
- Timeline edits (insert/delete/clear keyframe, copy/paste frames, layer operations) live
  in `include/flashreborn/document/TimelineOps.h`.

## Objects

Common fields: `id`, `name`, `type`, `transform`, optional `locked`.

```json
"transform": { "x": 220, "y": 212.5, "rotation": 0, "scaleX": 1, "scaleY": 1, "alpha": 1 }
```

`transform.x/y` is the object position in parent space. Shape geometry is normalized so
local `(0, 0)` is near its center.

| `type` | Extra fields |
| --- | --- |
| `"shape"` | `paths`, `fill`, `stroke` |
| `"text"` | `text` |
| `"bitmap"` | `assetId`, `width`, `height` |
| `"instance"` | `symbolId`, `instanceName`, `width`, `height` |
| `"group"` | `children` (objects in group-local space) |

### Shape geometry

```json
"paths": [
  { "subpaths": [
      { "closed": true,
        "nodes": [
          { "x": 22, "y": 0, "inX": 22, "inY": -12.15, "outX": 22, "outY": 12.15 }
        ] } } ]
```

- `inX/inY` and `outX/outY` are optional; when present they are absolute handle positions
  in the same local coordinate space as `x/y`.
- Closed subpaths are filled; strokes follow `stroke.cap` (`"butt"`, `"round"`,
  `"square"`) and `stroke.join` (`"miter"`, `"round"`, `"bevel"`).

### Fill and stroke

```json
"fill":   { "type": "linearGradient", "color": "#ffd166", "color2": "#ff8a3d", "angle": 60 }
"stroke": { "enabled": true, "color": "#7a4a00", "width": 2, "cap": "round", "join": "round" }
```

`fill.type`: `"none"`, `"solid"`, `"linearGradient"`, `"radialGradient"`. Colors are
`#rrggbb`.

### Text

```json
"text": {
  "content": "Haxe Script", "fontFamily": "DejaVu Sans", "fontSize": 28,
  "bold": true, "italic": false, "align": "center",
  "color": "#eef4ff", "letterSpacing": 0, "boxWidth": 540, "boxHeight": 50.4
}
```

`align`: `"left"`, `"center"`, `"right"`.

## Assets

```json
{ "id": "asset_dot", "name": "Dot", "type": "image", "path": "images/dot.png",
  "width": 8, "height": 8, "duration": 0 }
```

`type`: `"image"`, `"audio"`, `"font"`, `"other"`. `path` is relative to the `.assets`
folder. The Studio imports images, audio and font files as asset records and copies them
into `<stem>.assets/<subfolder>/`.

## Scripts (Haxe and Luau)

```json
{
  "id": "spin01", "name": "Spin.hx", "language": "haxe",
  "source": "package project.scripts;\n...class Script_spin01 extends Script {...}",
  "targetObjectId": "obj_a48f0024", "sceneId": ""
}
```

- `language`: `"haxe"` or `"luau"` (see `toString(ScriptLanguage)`).
- `targetObjectId`: optional; empty = global script (see notes below).
- `sceneId`: optional scene scope; empty = all scenes.
- Haxe scripts are exported as `source/project/scripts/Script_<id>.hx`; the class name in
  `source` must be `Script_<id>` in package `project.scripts`. See `SCRIPTING.md`.

## Visual scripts

```json
{
  "id": "vs_...", "name": "EventSheetDemo", "kind": "eventSheet",
  "targetObjectId": "", "sceneId": "",
  "variables": [ { "name": "started", "initial": "0" } ],
  "eventSheet": { "groups": [ { "name": "Input", "enabled": true, "rows": [ ... ] } ] },
  "blocks": [ ... ],
  "nodes": [ { "id": "n1", "type": "event_start", "x": 0, "y": 0, "settings": {} } ],
  "links": [ { "id": "l1", "fromNode": "n1", "fromPin": "then", "toNode": "n2", "toPin": "in" } ]
}
```

`kind`: `"eventSheet"`, `"blocks"`, or `"nodes"`. All three sub-structures can be present
at the same time; conversions between kinds are explicit (`src/scripting/Conversions.cpp`).
Details are in `VISUAL_SCRIPTING.md`.

**Note on `targetObjectId`:** validation checks resource ids but does not require
`targetObjectId` to be an existing object id. Studio writes the target object's name when
choosing a target for visual scripts and script files, and the exporter resolves ids to
object names before compiling or generating the registry (falling back to the raw value
when it is already a name).

## Validation

`projectio::validate(json, options)` returns issues with code, message, path and severity
(error/warning). Errors block loading and export. Examples of checks:

- Errors: wrong/missing top-level types, unknown object type, shape without `paths`,
  text without settings, non-contiguous spans (`frame_gap`), span length < 1,
  duplicate scene/symbol/asset/script/target ids, dangling node links, missing entry
  scene, unknown visual script kind, invalid variables/rows/conditions/actions.
- Warnings: duplicate object/layer ids, missing symbol or asset references, invalid text
  box, missing asset files on disk (`missing_asset_file`, when `options.assetRoot` is
  set), empty entry scene.
- `ValidationOptions::missingAssetFileIsError` is used by packaging so a package never
  silently omits a file.

`ValidationResult::summary()` gives a short message; `test_core` covers validation,
migration and backup/recovery behavior.

## Migration

`projectio::migrate(json, targetVersion, &notes)` migrates older documents. Current
migration: **v0 → v1** (draft documents where `frameRate` lived in `meta` and layers
stored `objects`/`length`/`tween` directly instead of `spans`). Documents with a
`schemaVersion` greater than the supported version are rejected with a clear error.

## `.fbrpkg` packages

A package is an uncompressed-entry ZIP (stored entries, CRC32) written by the internal ZIP
module (`src/core/Zip.cpp`):

```text
manifest.json    { format: "flashreborn.package", packageVersion: 1, schemaVersion,
                   name, projectId, createdAt, entry: "project.fbr", assets: [paths] }
project.fbr      serialized project at the current schema version
assets/<path>    every asset referenced in project.assets[]
```

- `packageProject` validates with `missingAssetFileIsError = true` first, rejects unsafe
  asset paths, and fails with a clear error rather than omitting files.
- `unpackPackage(packagePath, targetFbrPath)` checks the manifest format and schema
  version, writes assets to `<target>.assets` and rejects unsafe paths.
- Verified by `test_core` and `test_export` (package → unpack → load round trip).
