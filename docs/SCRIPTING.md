# Scripting

Status labels: **Implemented**, **Partial**, **Planned**, **Unsupported**.

Flash: Reborn has three ways to add behavior to a project:

1. **Visual scripting** (event sheets, blocks, node graphs) → compiled to the shared
   Script IR. See `VISUAL_SCRIPTING.md`.
2. **Haxe scripts** → compiled with the HaxeFlixel player.
3. **Luau scripts** → stored, edited and exported; runtime execution is **planned**.

All three are meant to drive the same runtime API (`include/flashreborn/runtime/RuntimeApi.h`
and the Haxe `Runtime` class).

## Haxe scripts

Status: **Implemented** (authoring + export + registry generation; exported project builds
for HTML5). Scripts were **not** executed in a browser here.

### Project resource

A Haxe script is an entry in `project.scripts[]` (`"language": "haxe"`) with:

- `id` — short identifier. It becomes the class name `Script_<id>` and the file name
  `Script_<id>.hx`.
- `name` — display name (for example `Spin.hx`).
- `source` — full Haxe source. The exporter writes it unchanged. It must declare
  `package project.scripts;` and `class Script_<id> extends Script`.
- `targetObjectId` — optional object to attach to. Studio stores the target object's
  **name** (or id); the exporter resolves ids to names and passes the name to the runtime
  as `self`.
- `sceneId` — optional scene scope; empty means the script runs in every scene.

The Studio Scripts dock has templates that generate the correct package, import, and class
name. If the class name does not match `Script_<id>`, the exporter adds a warning to the
export log.

### Script class

```haxe
package project.scripts;

import flashreborn.Script;

class Script_spin01 extends Script
{
    var time:Float = 0;

    override public function onStart():Void
    {
        log("Spin.hx started");
    }

    override public function onUpdate(dt:Float):Void
    {
        time += dt;
        if (exists("Star")) setProp("Star", "rotation", time * 60);
    }

    override public function onMessage(name:String, payload:String):Void
    {
        if (name == "reset") time = 0;
    }

    override public function onDestroy():Void {}
}
```

Lifecycle:

- `onStart()` — called when the script's scene becomes active.
- `onUpdate(dt)` — called every frame with delta seconds.
- `onMessage(name, payload)` — called for `emit(...)` messages.
- `onDestroy()` — called when leaving the scene or stopping the host.

Errors thrown in a callback are caught by `ScriptHost` and logged as
`Script error [<name>] <callback>: <message>`; other scripts keep running.

### Script API (`flashreborn.Script`)

| Method | Purpose |
| --- | --- |
| `log(message)` | Write to the runtime log |
| `getVar(name)` / `setVar(name, value)` | Global runtime variables |
| `target(object)` | Resolve empty name to `self`, otherwise return the name |
| `getProp(object, property)` / `setProp(object, property, value)` | Read/write object properties (`x`, `y`, `rotation`, `scaleX`, `scaleY`, `alpha`, ...) |
| `exists(object)` | True when the object exists in the current scene |
| `destroy(object)` | Remove an object |
| `spawn(name, x, y)` | Spawn an object/symbol instance |
| `gotoScene(sceneNameOrId)` / `nextScene()` | Change scene |
| `gotoFrame(object, frame, play = true)` | Control a symbol instance timeline |
| `playSound(assetName)` | Play a sound asset |
| `emit(message, payload = "")` | Queue a runtime message |
| `keyPressed(key)` / `keyJustPressed(key)` / `keyJustReleased(key)` | Keyboard queries |
| `mousePressed()` / `mouseJustPressed()` / `mouseX()` / `mouseY()` | Mouse queries |
| `collides(a, b)` | Bounding-box collision between two objects |
| `elapsed()` / `delta()` | Seconds since start / last frame delta |

The `self` target is passed when the registry entry is generated:

```haxe
// source/flashreborn/generated/ScriptRegistry.hx (generated, do not edit)
host.add("spin01", new project.scripts.Script_spin01(), "Spin.hx", "Star");
```

## Luau scripts

Status: **Partial / planned**.

Implemented:

- Luau scripts are project resources (`"language": "luau"`), with the same `id`, `name`,
  `source`, `targetObjectId`, `sceneId` fields.
- Studio's Scripts dock edits Luau source with syntax highlighting and a template.
- The Haxe/Lime exporter writes each Luau script to `<export>/luau/scripts/<id>.luau`,
  copies `runtime/luau` to `<export>/luau/runtime` and `runtime/shared` to
  `<export>/luau/shared`, and logs that Luau requires a native (cpp) Lime target.
- The Haxe runtime (`LuauHost.hx`) counts Luau scripts and logs one clear message per run
  that Luau execution is not implemented in this build.

Not implemented (planned):

- Executing Luau through hxluau in native (cpp) builds.
- Exposing the runtime API to Luau. The intended global helpers match the runtime API
  names used in `examples/luau_script.fbr`: `log`, `exists`, `setProperty`, plus
  `onStart` / `onUpdate(dt)` / `onMessage(name, payload)` handlers.
- Luau cannot work on HTML5: hxluau supports cpp targets only.

## Shared runtime API

The C++ `fbr::runtime::RuntimeApi` interface defines operations common to all languages
(see `RUNTIME.md`). `IrExecutor` executes compiled visual scripts against it. The Haxe
`Runtime` class implements the same operations on HaxeFlixel and is what Haxe scripts call
through the `Script` base class. A future Luau binding is expected to call the same
operations through hxluau.

## Expression language (visual scripts)

All three visual-script compilers share one expression parser
(`src/scripting/ExpressionParser.cpp`). It is used for variable initializers, condition
values, printed message values, and block/node inputs.

Supported syntax:

- Numbers (`12`, `3.5`), strings (`"hello"`), booleans (`true`, `false`).
- Variables: plain identifiers (`speed`, `coins`).
- Object properties: `Object.property` or `self.property`.
- Arithmetic: `+ - * / %`, parentheses, unary `-`.
- Comparisons: `== != < <= > >=`, logic `&& || !`.
- Built-in calls: `random(a, b)`, `min`, `max`, `abs`, `floor`, `ceil`, `round`, `sqrt`,
  `pow`, `sin`, `cos`, `tan`, `distance(a, b)`.

Details of the grammar and built-ins are in `include/flashreborn/scripting/VisualScriptCompile.h`.
In `debug_log` / `log` inputs, plain text that is not a valid expression is treated as a
string literal; other inputs report an error when an expression cannot be parsed. Compile
errors are reported with context (script, group/row, action, input) and never silently
ignored.

## Script IR

The shared IR (`include/flashreborn/scripting/ScriptIr.h`) has:

- `IrExpr`: literals (number/bool/string), variable, property, unary, binary, call.
- `IrStmt`: `SetVar`, `AddVar`, `SetProperty`, `Destroy`, `Spawn`, `GotoScene`,
  `NextScene`, `GotoFrame`, `PlaySound`, `Log`, `Emit`, `If`, `Repeat`, `Break`,
  `Continue`, `Return`, and expression statements.
- `IrHandler`: trigger (`OnStart`, `OnUpdate`, `OnKeyPressed`, `OnKeyReleased`, `OnClick`,
  `OnCollision`, `OnMessage`, `OnTimer`), subject, other, guard, body.
- `IrFunction` and `ScriptProgram` (handlers, functions, variables, self name).

`IrExecutor` (`src/runtime/IrExecutor.cpp`) runs programs against `RuntimeApi`; semantics
and coverage are tested in `tests/unit/test_scripting.cpp`.
