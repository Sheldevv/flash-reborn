# Runtime

Status labels: **Implemented**, **Partial**, **Planned**, **Unsupported**.

The player runtime is a HaxeFlixel (Haxe/Lime) project in `runtime/haxe`. It reads
`assets/project/project.fbr` directly with its own JSON parser (no C++ at runtime). The
native libraries share the same runtime API definition so scripts and the IR executor use
the same operations.

## What is verified

- `runtime/haxe` builds with `haxelib run lime build html5` (exit 0).
- Exported projects (including a generated script registry and a Haxe script) build with
  `haxelib run lime build html5` from the exporter test.
- **The player has not been run in a browser, emulator, or device.** Rendering, input,
  sound, and script lifecycle behavior below describe the code and the shared API; they
  are not runtime-verified.

## Layered design

```text
include/flashreborn/runtime/RuntimeApi.h   language-independent operations + Value
src/runtime/IrExecutor.cpp                 executes the compiled Script IR (C++, tested)
runtime/haxe/source/flashreborn/           HaxeFlixel implementation of the same API
```

### C++ RuntimeApi

`fbr::runtime::RuntimeApi` (see `include/flashreborn/runtime/RuntimeApi.h`) covers:

- Variables: `getVariable`, `setVariable`, `hasVariable`.
- Objects: `objectExists`, `getProperty`, `setProperty`, `destroyObject`, `spawnObject`.
- Scenes/timelines: `gotoScene`, `nextScene`, `currentScene`, `gotoFrame`.
- Audio: `playSound`.
- Events: `emit`.
- Input: `keyPressed`, `keyJustPressed`, `keyJustReleased`, `mousePressed`,
  `mouseJustPressed`, `mousePosition`.
- Collision/picking: `objectsCollide`, `pointInObject`.
- Debug/timing: `log`, `deltaTime`, `elapsedTime`.

Values are `Number`, `Bool`, or `String` (`fbr::runtime::Value`). Empty object names mean
the script's own target object (`self`).

`IrExecutor` runs `scripting::ScriptProgram` (the shared visual-script IR) against any
`RuntimeApi`: variables, handlers, timers, messages, functions, loops, built-ins, and
error collection. It is verified by `test_scripting` (22 tests). It is used by tests and
is intended for the Studio debugger/simulator.

## HaxeFlixel runtime (`runtime/haxe`)

| File | Responsibility |
| --- | --- |
| `source/Main.hx` | Flixel game state host; creates the runtime from the embedded project, sizes the window from the entry scene/runtime config, advances `Runtime.update(dt)` |
| `source/flashreborn/RuntimeBoot.hx` | Loads and parses `assets/project/project.fbr` via `AssetProvider` / `Types.ProjectData.parse`; instantiates `Runtime` |
| `source/flashreborn/RuntimeState.hx` | `FlxState` that owns the live `RuntimeWorld` display and delegates updates |
| `source/flashreborn/Runtime.hx` | Gateway object: scenes, variables, object API, input, sound, messages, logging, missing-asset logs; registers Haxe scripts |
| `source/flashreborn/RuntimeWorld.hx` | Builds scene objects from project data, runs timelines/tweens, symbol playback (Graphic/MovieClip/Button states), collision and picking |
| `source/flashreborn/TimelineEval.hx`, `Easing.hx` | Frame lookup and tween interpolation matching the document model |
| `source/flashreborn/ShapeRasterizer.hx` | Converts vector paths (lines and cubic Beziers, fills/strokes) into Flixel shapes |
| `source/flashreborn/SceneObject.hx` | Live object wrapper (properties, transform, tween targets) |
| `source/flashreborn/AssetProvider.hx` | Resolves embedded assets (`assets/project/assets/...`), bitmaps and sounds; logs missing files |
| `source/flashreborn/Script.hx` | Base class for Haxe scripts |
| `source/flashreborn/ScriptHost.hx` | Script registry, metadata binding, lifecycle dispatch with per-script error isolation |
| `source/flashreborn/LuauHost.hx` | Reports Luau scripts as unavailable (execution planned) |
| `source/flashreborn/Types.hx` | `ProjectData`, `SceneData`, `ScriptData`, parser for the `.fbr` JSON |
| `source/flashreborn/generated/ScriptRegistry.hx` | Overwritten by the exporter with `host.add(...)` entries for Haxe scripts |
| `source/flashreborn/TimelineEval.hx` etc. | See `TimelineEval.hx` for exact interpolated properties |

The Haxe project does not copy `runtime/haxe/bin` into exports; the exporter copies
`Project.xml` and `source/` and then embeds `assets/project/project.fbr` plus asset files.

### Scenes, objects and timelines

- The entry scene is `runtime.entrySceneId` (falling back to the first scene).
- Window size: `runtime.viewportWidth/Height` when ≥ 64, otherwise the entry scene size.
- Scene layers are drawn from the last layer to layer 0 (layer 0 on top).
- Frame selection, motion tween interpolation and easing follow the same formulas as the
  C++ `TimelineEval` (transforms, alpha, colors, stroke width, font size).
- Symbols: Graphic follows the parent timeline, MovieClip keeps its own timeline, Button
  selects its frame from hover/press state (frames 0–3: Up/Over/Down/Disabled).
- Missing bitmaps/symbols/sounds are logged once per item with a clear message
  (`Runtime.logMissingBitmap`, `logMissingSymbol`, `logMissingSound`) instead of failing
  silently.

### Input and sound

- Keys are read through `FlxG.keys` with normalized names (`SPACE`, `LEFT`, `ARROWLEFT`,
  `ENTER`, `ESC`/`ESCAPE`, `CTRL`, `ANY`, ...). Scripts can query pressed, just pressed,
  and just released.
- Mouse state and position come from `FlxG.mouse`.
- `playSound(nameOrId)` resolves project assets and plays them with `FlxG.sound`.

### Runtime API exposed to Haxe scripts

`flashreborn.Script` (base class; see `SCRIPTING.md` for the full list) wraps `Runtime`:

```haxe
override public function onStart():Void
override public function onUpdate(dt:Float):Void
override public function onMessage(name:String, payload:String):Void
override public function onDestroy():Void
```

Helpers: `log`, `getVar`, `setVar`, `target`, `getProp`, `setProp`, `exists`, `destroy`,
`spawn`, `gotoScene`, `nextScene`, `gotoFrame`, `playSound`, `emit`, `keyPressed`,
`keyJustPressed`, `keyJustReleased`, `mousePressed`, `mouseJustPressed`, `mouseX`,
`mouseY`, `collides`, `elapsed`, `delta`.

## What the runtime does not do yet

- **Visual scripts:** the Haxe player does not embed an IR interpreter or the IR executor.
  The exporter compiles every visual script with the C++ compiler to validate it and logs
  the result; visual script actions are not executed by the exported player. (Planned.)
- **Luau:** `LuauHost.hx` counts Luau scripts and logs:
  `Luau: N script(s) found. Luau execution through hxluau is not implemented in this runtime build; ...`
  hxluau 1.0.0 is installed and supports cpp targets only, but no binding is wired yet.
  (Planned.)
- **Native (cpp) Lime builds:** the runtime is written in portable Haxe and hxluau is
  intended for cpp targets, but only the HTML5 build was compiled here. (Partial.)

## Building and testing the runtime

```bash
cd runtime/haxe
haxelib run lime build html5     # -> bin/html5/bin/index.html, FlashRebornPlayer.js
```

To check the player with a real project, export a project first (Studio or
`test_export` with `FBR_REAL_BUILD=1`) and serve the generated folder
`<export>/bin/html5/bin` with any static file server. That manual browser check has not
been done yet.
