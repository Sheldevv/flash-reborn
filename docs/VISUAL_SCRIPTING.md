# Visual scripting

Status: **Implemented** in the document model, Studio UI, compilers, conversions and the
C++ IR executor. **Partial** at runtime: the Haxe player only validates visual scripts
during export and does not execute them yet (see the end of this document).

Visual scripting lets authors build behavior without typing code. Three separate editors
edit the same project resources, in this UI order:

1. **Event sheet** (event/behavior sheet): trigger conditions with actions, grouped, with
   optional sub-events.
2. **Blocks**: `When ...` event blocks containing nested statement blocks.
3. **Nodes**: a graph of event, statement, flow and data nodes connected with links.

All three compile to one **Script IR** and can be converted between kinds where the
information allows it. The editors live in `src/studio/VisualScriptPanel.cpp`; compilers
and conversions live in `src/scripting/`.

![Visual Scripting dock](images/studio-visual-scripting.png)

## Data model

Defined in `include/flashreborn/document/VisualScript.h`; stored in `project.visualScripts[]`.

```cpp
struct VisualScript {
    std::string id, name;
    VisualScriptKind kind;          // EventSheet | Blocks | Nodes
    std::string targetObjectId;     // optional; empty = global
    std::string sceneId;            // optional; empty = all scenes
    std::vector<VariableDef> variables; // name + initial expression
    EventSheet eventSheet;
    std::vector<VisualBlock> blocks;
    std::vector<VisualNode> nodes;
    std::vector<VisualLink> links;
};
```

- `VariableDef { name, initial }` — typed loosely; `initial` is an expression string.
- Event sheet: `EventSheet { groups[] }` → `EventGroup { name, enabled, rows[] }` →
  `EventRow { conditions[], actions[], subEvents[], enabled, comment }`.
  - `EventCondition { type, subject, op, value }`.
  - `EventAction { type, target, property, op, value, value2 }`.
- Blocks: `VisualBlock { id, type, inputs (string map), body[], elseBody[] }`.
- Nodes: `VisualNode { id, type, x, y, settings }`, `VisualLink { id, fromNode, fromPin,
  toNode, toPin }`.

Inputs that represent values are stored as **expression source strings** in the shared
expression language (see `SCRIPTING.md`).

## Studio UI

The Visual Scripting dock (tabbed with Timeline/Console/Scripts at the bottom; open with
View → Panels → Visual Scripting or Window menu) contains:

- Script list with kind badge, New Script, Delete.
- Name, Target (Global or an object in the project), kind selector (Event Sheet / Blocks /
  Nodes) and a Compile button.
- **Event Sheet editor**: group tree with Add Group / Add Event / Add Condition / Add
  Action / Delete; conditions and actions tables for the selected event row; sub-events
  are shown in the event tree. Cells are edited in place.
- **Block editor**: toolbox of event and statement blocks; Blockly-style nested tree with
  add/remove input and nested statement bodies.
- **Node editor**: palette of node types from the node registry, a graphics view with
  draggable nodes, typed pins and links, inspector for node settings, add/remove links.
- Output pane showing compile results and conversion notes.

Changing the kind converts the script data with `scripting::convertVisualScript` and shows
notes for anything that could not be represented (see Conversions). The conversion is
always explicit and reports why it refuses or drops content; it never silently produces an
empty script.

UIs are separate per kind; they share the conversion and compiler layer only.

## Compilers

Entry points in `include/flashreborn/scripting/VisualScriptCompile.h`:

```cpp
CompileResult compileEventSheet(const VisualScript&, const std::string& selfName = "");
CompileResult compileBlocks(const VisualScript&, const std::string& selfName = "");
CompileResult compileNodes(const VisualScript&, const std::string& selfName = "");
CompileResult compileVisualScript(const VisualScript&, const std::string& selfName = "");
```

`CompileResult` holds `ok`, the `ScriptProgram`, and `errors[]` (context-rich messages).
`selfName` is the name of the attached target object; empty target references (`target`
left blank, or `self`) resolve to it.

### Event sheet

- Each event row must contain **exactly one trigger** condition (rows without a trigger or
  with several report an error). Trigger conditions:
  - `start`, `update` (no subject)
  - `keyPressed`, `keyReleased` (subject = key name, e.g. `Space`, `Left`, `Enter`)
  - `collision` (subject = object A, value = object B)
  - `objectClicked` (subject = object name; empty means any object/self)
  - `message` (subject = message name)
  - `timer` (subject = positive seconds literal)
- Non-trigger guard conditions on the same row: `always`, `variableCompare` (subject =
  variable, op = comparison, value = expression), `expression` (value = boolean
  expression). Sub-events may only use non-trigger guard conditions, not triggers.
- Actions:
  - `set` / `add`: target = variable name, value = expression.
  - `setProperty`: target = object, property = property name, value = expression.
  - `destroy`: target = object.
  - `spawn`: target = object/symbol name, value = x expression, value2 = y expression.
  - `gotoScene`: target = scene name; `nextScene`: no arguments.
  - `gotoFrame`: target = object, value = frame expression, value2 = `"play"` or `"stop"`
    (empty = stop).
  - `playSound`: target = asset name.
  - `log`: value = expression; value2 (optional) is appended with a space.
  - `emit`: target = message name; value (or value2) = optional payload expression.
- Variable initializers are compiled first; invalid identifiers or expressions are errors.
- Messages are queued during an update and dispatched after polling handlers
  (`IrExecutor::update`), with a dispatch limit to stop emit/message loops.

### Blocks

Event blocks (top-level): `event_when_started`, `event_every_update`,
`event_when_key` (`key`), `event_when_clicked` (`object`), `event_when_collision`
(`a`, `b`), `event_when_message` (`message`), `event_every_seconds` (`seconds`).

Statement blocks: `control_if` (body + `elseBody`), `control_repeat` (`times`),
`variables_set` / `variables_change` (`variable`, `value`), `object_set_property`
(`object`, `property`, `value`), `object_destroy` (`object`), `object_spawn` (`name`,
`x`, `y`), `object_move_by` (`object`, `dx`, `dy`), `scene_goto` (`scene`),
`scene_next`, `sound_play` (`sound`), `debug_log` (`value`), `event_emit` (`message`,
`payload`), `function_define` / `function_call`, `control_return`, `control_break`,
`control_continue`.

Statement blocks outside an event or function are compile errors. Missing required inputs
are reported with the block context.

### Node graph

- Node types are declared in a registry (`src/scripting/NodeRegistry.cpp`) with typed pins
  (exec or data; input or output) and default values.
- Exec pins: `event_start`, `event_update`, `event_key`, `event_click`, `event_collision`,
  `event_message`, `event_timer`; flow/statement nodes for branch (`if`/`else`), loops
  (`for_count`, `while`-style loop nodes), function entry/call/return, break/continue;
  action nodes (`set_property`, `set_variable`, `add_variable`, `destroy`, `spawn`,
  `goto_scene`, `next_scene`, `goto_frame`, `play_sound`, `log`, `emit`).
- Data/expression nodes: constants (`number`, `string`, `bool`), `variable`, `self`,
  `compare`, `and`, `or`, `not`, arithmetic (`add`, `sub`, `mul`, `div`), and property
  reads.
- Graph validation checks: unknown node types, unknown pins, duplicate links into an
  input pin, links between incompatible pin kinds, exec cycles, and missing event entry
  nodes. Errors are returned from compilation with the node/link context.
- The compiler produces the same handlers/statements/functions IR as the other compilers.

The exact node and pin names are defined in `src/scripting/NodeRegistry.cpp` and the
`VisualScriptCompile.h` header; the Studio node palette and inspector are generated from
the same registry.

## Conversions

`include/flashreborn/scripting/VisualScriptCompile.h` exposes:

```cpp
struct ConversionResult {
    bool ok;
    VisualScript script;       // converted result when ok (or partial with notes)
    std::vector<std::string> notes;
    std::vector<std::string> errors;
};
ConversionResult convertVisualScript(const VisualScript& source, VisualScriptKind target);
ConversionResult eventSheetToBlocks(const VisualScript&);
ConversionResult eventSheetToNodes(const VisualScript&);
ConversionResult blocksToEventSheet(const VisualScript&);
ConversionResult blocksToNodes(const VisualScript&);
ConversionResult nodesToBlocks(const VisualScript&);
ConversionResult nodesToEventSheet(const VisualScript&);
```

Rules:

- **Event sheet → Blocks / Nodes**: each event row becomes one event block / event node
  with a chain of statement blocks/nodes; guard conditions become `control_if` (blocks) or
  branch nodes; sub-events become nested `control_if` statements; actions map to the
  corresponding statement blocks/nodes. Unsupported constructs are reported.
- **Blocks → Event sheet**: event blocks become rows; only constructs that have an event
  sheet equivalent are converted. Statement blocks that are not event blocks produce
  errors/notes instead of being discarded silently (for example loops, function
  definitions, or non-event top-level blocks).
- **Nodes ↔ Blocks / Event sheet**: the node graph must have a single well-formed event
  entry chain; graphs with unsupported flow (e.g. multiple entries, irreducible loops,
  missing pins) are refused with errors.
- Same-kind conversion returns a copy with a note.
- Conversions preserve variables, name, target object and scene scope.

Coverage: `test_scripting` checks event sheet → blocks → event sheet runtime equivalence,
blocks → event sheet refusals, nodes conversions, and same-kind conversion.

## Validation and errors

- `ProjectIO::validate` checks visual script shape at the JSON level (kind, variables,
  event rows, duplicate node/link ids, dangling links).
- Compilers perform the semantic validation. Exported projects compile every visual script
  in the exporter and write each error to the export log; export continues with a warning
  count so broken scripts are visible but do not hide other export work.
- Studio's Compile button and Debug → Compile All Visual Scripts run the same compiler
  and show results in the output pane / console.

## Runtime execution

- **C++ (`IrExecutor`)**: runs compiled programs against any `RuntimeApi`. Verified in
  `test_scripting` for triggers, guards, messages, timers, functions, loops, built-ins,
  variable scope, self resolution, and error reporting.
- **Haxe player**: **not implemented yet**. The exported player does not interpret visual
  scripts; only Haxe scripts registered in `ScriptRegistry` run. This is the largest
  scripting gap and the first item in `ROADMAP.md`.
- **Luau**: not related to the IR compilers; see `SCRIPTING.md`.

## Testing

`tests/unit/test_scripting.cpp` (22 tests) covers:

- Expression parsing and evaluation, built-ins, short-circuit logic, string concatenation.
- Event sheet compilation: triggers, guards, sub-events, actions, variables, errors for
  duplicate triggers, unknown condition/action types, bad operators, missing inputs.
- Blocks compilation: events, statements, nested bodies, functions, errors for misplaced
  statements and missing inputs.
- Node graph validation and compilation.
- Conversions between the three kinds (including refusal cases).
- `IrExecutor` execution against an in-memory `RuntimeApi`: start/update, keys, mouse
  click, collisions, timers, messages, emit limits, scene changes, sound, spawn/destroy,
  property mutations, function calls and recursion, error collection, random seeding.
