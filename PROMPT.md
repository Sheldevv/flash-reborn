# Flash: Reborn — Complete Project Implementation Brief

You are the lead software architect and implementation engineer responsible for building **Flash: Reborn**, a modern, cross-platform, open-source multimedia authoring environment inspired by the creative workflow of classic Flash Professional.

Your task is to build a real, usable application and its supporting ecosystem—not merely a prototype, mockup, UI demonstration, or collection of disconnected scaffolding.

The goal is to recreate the flexibility and creative workflow that made classic Flash so powerful while designing a modern architecture for animation, interactive content, 2D games, scripting, visual programming, plugins, and cross-platform publishing.

You have permission to make reasonable engineering decisions, but preserve the requirements and architectural decisions below.

---

# 1. Product vision

Flash: Reborn consists of three main products:

### Flash: Reborn Studio
The primary desktop authoring environment.

Users should be able to:
- Create animations.
- Draw and edit vector graphics.
- Build interactive scenes.
- Create 2D games.
- Animate characters and objects.
- Write scripts.
- Use visual scripting.
- Import and manage media assets.
- Preview projects.
- Debug projects.
- Export finished projects to multiple platforms.

The interface should be heavily inspired by the workflow of classic Flash Professional: Stage, Timeline, Layers, Properties, Library, Tools, and a flexible panel-based workspace.

However, implement the interface independently. Do not copy proprietary Adobe code, assets, icons, or branding.

### Flash: Reborn Player
A standalone runtime capable of opening and executing published Flash: Reborn projects.

It should eventually support:
- Packaged projects.
- Animation playback.
- Interactive scenes.
- Haxe scripts.
- Luau scripts.
- Input handling.
- Audio and media.
- Game execution.

### Flash: Reborn SDK
The developer ecosystem for:
- Runtime APIs.
- Scripting APIs.
- Plugin development.
- Custom tools.
- Custom exporters.
- Custom asset importers.
- Runtime extensions.

These products should share a common architecture and project specification.

---

# 2. Technology stack — REQUIRED DECISIONS

Do not replace these technologies without a compelling technical reason and a documented explanation.

## Desktop application

**Language:** C++23  
**GUI:** Qt 6 Widgets  
**Build system:** Xmake

Use Qt Widgets for the traditional desktop authoring interface.

Use:
- `QMainWindow` for the main application.
- `QDockWidget` for movable and dockable panels.
- Qt menus and toolbars.
- Custom widgets for the Stage, Timeline, Library, Properties, and visual scripting editors.
- Qt models where appropriate for structured data.

The Stage should be a dedicated rendering subsystem, not a collection of ordinary Qt widgets.

Start with a practical rendering implementation using QPainter and custom geometry. Design the renderer so a GPU-accelerated backend can be introduced without rewriting the document model.

## Build system

Xmake is the official build and dependency management system.

Use Xmake for:
- Studio.
- Core libraries.
- Renderer.
- Native SDK components.
- Tests.
- Native plugins.

Do not make CMake the primary build system. CMake interoperability for individual third-party dependencies is acceptable.

The Haxe build pipeline should remain a separate, properly integrated pipeline rather than being forced through Xmake.

## Scripting and runtime

**Primary language: Haxe.**

**Alternative language: Luau.**

Use:
- Haxe for the primary scripting environment.
- HaxeFlixel as the default 2D game runtime/framework.
- OpenFL and Lime as the underlying framework dependencies.
- `hxluau` for Luau integration.

References:
- HaxeFlixel: https://haxeflixel.com/
- OpenFL: https://openfl.org/
- Lime: https://lime.openfl.org/
- hxluau: https://github.com/Ajwyunsx/hxluau
- hxluau Haxelib: https://lib.haxe.org/p/hxluau

Important: hxluau uses Haxe/HXCPP bindings. Verify actual target compatibility rather than assuming that Luau integration automatically works on every Haxe target.

Haxe and Luau must be first-class scripting options.

Both scripting languages must access a shared Flash: Reborn API.

---

# 3. Cross-platform requirements

Design the project with cross-platform development as a core requirement.

Initial desktop targets:

| Platform | Architecture |
|---|---|
| Windows | x86_64 |
| Linux | x86_64 |
| Linux | aarch64 |
| macOS | x86_64 |
| macOS | arm64 |

Future targets:
- Windows ARM64.
- macOS universal binaries.
- Android.
- iOS.
- Web.

Do not hardcode Linux-specific or Windows-specific assumptions into the core application.

Keep filesystem operations, paths, platform integration, input handling, and native dependencies behind appropriate abstractions.

Xmake should make target configuration and toolchain selection straightforward.

Cross-compilation must be tested with actual available toolchains. Do not claim that a platform is supported merely because a target name exists.

---

# 4. Project architecture

Build Flash: Reborn as a modular application.

Suggested repository layout:

```text
FlashReborn/
├── xmake.lua
├── README.md
├── LICENSE
├── docs/
│   ├── ARCHITECTURE.md
│   ├── PROJECT_FORMAT.md
│   ├── RUNTIME.md
│   ├── SCRIPTING.md
│   ├── PLUGINS.md
│   └── BUILDING.md
│
├── include/
│   └── flashreborn/
│       ├── core/
│       ├── document/
│       ├── animation/
│       ├── renderer/
│       ├── runtime/
│       ├── scripting/
│       └── plugins/
│
├── src/
│   ├── studio/
│   ├── core/
│   ├── document/
│   ├── animation/
│   ├── renderer/
│   ├── timeline/
│   ├── tools/
│   ├── library/
│   ├── properties/
│   ├── scripting/
│   │   ├── haxe/
│   │   ├── luau/
│   │   ├── blocks/
│   │   ├── nodes/
│   │   ├── events/
│   │   └── ir/
│   ├── runtime/
│   ├── exporters/
│   └── plugins/
│
├── runtime/
│   ├── haxe/
│   ├── luau/
│   └── shared/
│
├── resources/
│   ├── icons/
│   ├── themes/
│   └── defaults/
│
├── plugins/
│
├── tests/
│   ├── unit/
│   ├── integration/
│   └── projects/
│
└── examples/
    ├── animation/
    ├── interactive/
    └── games/
```

You may improve this structure, but maintain clear separation between:
- Editor.
- Document model.
- Rendering.
- Animation.
- Runtime.
- Scripting.
- Visual scripting.
- Exporting.
- Plugins.

Avoid circular dependencies.

The document model must not depend on Qt widgets or HaxeFlixel classes.

---

# 5. Native project format

Create an independent Flash: Reborn project format.

Proposed extensions:

- `.fbr` — project/document file.
- `.fbrpkg` — packaged, distributable project.

Design a versioned project specification.

The project format should represent:

- Project metadata.
- Canvas dimensions.
- Frame rate.
- Scenes.
- Layers.
- Frames.
- Keyframes.
- Vector objects.
- Bitmap assets.
- Symbols.
- Instances.
- Animation data.
- Tweens.
- Text objects.
- Audio.
- Scripts.
- Visual scripting graphs.
- Asset references.
- Runtime configuration.
- Export configuration.

Use a maintainable, versioned serialization format. JSON is suitable for the initial document representation.

Keep large binary assets separate from document metadata.

The `.fbrpkg` format should package the project manifest and required assets into a distributable archive.

Requirements:
- Schema versioning.
- Validation.
- Safe asset paths.
- Relative asset references.
- Missing asset detection.
- Project recovery after interrupted writes.
- Save and Save As.
- Autosave.
- Backup/recovery support.
- Project migration between schema versions.

Do not serialize internal Qt objects or HaxeFlixel objects directly.

The format must remain independent of the execution framework.

---

# 6. Studio interface

The interface should feel like a serious multimedia authoring application.

Use a traditional dockable desktop workspace.

The default workspace should contain:

1. Stage in the center.
2. Timeline underneath the Stage.
3. Tools panel on the left.
4. Properties panel on the right.
5. Library panel on the right or docked alongside Properties.
6. Main menu and toolbar at the top.

Users should be able to:
- Move panels.
- Resize panels.
- Dock and undock panels.
- Reset the workspace.
- Save workspace layouts.
- Switch between editing workspaces.

Provide a professional dark theme as the initial default, with a clean light theme as well.

Avoid excessive gradients, unnecessary animations, giant rounded cards, and generic dashboard styling.

This is a creative desktop application. Prioritize usable density, precision, and clear visual hierarchy.

## Main menu

Implement a conventional menu structure:

- File
- Edit
- View
- Insert
- Modify
- Arrange
- Control
- Debug
- Window
- Help

Add context-sensitive menus where appropriate.

---

# 7. Stage editor

The Stage is the primary visual editing surface.

It must support:

- Configurable stage width and height.
- Background color.
- Zoom.
- Pan.
- Fit to window.
- Center stage.
- Grid.
- Rulers.
- Guides.
- Snapping.
- Selection.
- Multi-selection.
- Object movement.
- Resizing.
- Rotation.
- Transform handles.
- Alignment.
- Distribution.
- Grouping and ungrouping.
- Object ordering.
- Copy and paste.
- Undo and redo.

## Drawing tools

Implement an extensible tool system.

Initial tools:

- Selection.
- Subselection.
- Free transform.
- Hand/pan.
- Zoom.
- Rectangle.
- Rounded rectangle.
- Ellipse.
- Line.
- Pencil/freehand.
- Brush.
- Pen/bezier.
- Text.
- Eyedropper.
- Eraser.

Support vector fills and strokes, including:
- Solid colors.
- Stroke width.
- Stroke style.
- Opacity.
- Gradients where practical.

Implement proper selection and editing of vector objects.

The editor should support paths and Bézier curves rather than treating all drawings as flat bitmap images.

## Text

Provide editable text objects.

Support:
- Text content.
- Font family.
- Font size.
- Weight.
- Alignment.
- Color.
- Letter spacing where practical.
- Text box dimensions.

---

# 8. Timeline and animation system

The Timeline is one of the most important parts of the entire application.

It should provide a familiar frame-based animation workflow.

Support:

- Layers.
- Layer names.
- Layer visibility.
- Layer locking.
- Layer ordering.
- Layer folders or grouping.
- Frame numbers.
- Keyframes.
- Blank keyframes.
- Frame spans.
- Frame insertion.
- Frame deletion.
- Frame duplication.
- Frame selection.
- Frame copying and pasting.
- Timeline playback.
- Looping.
- Frame rate configuration.

Implement a proper animation document model.

## Keyframes

Support:
- Position.
- Rotation.
- Scale.
- Opacity.
- Color properties.
- Vector shape state.
- Text properties.
- Other animatable object properties.

## Tweening

Support:
- Motion tweens.
- Property interpolation.
- Easing functions.
- Custom easing curves.
- Tween duration.
- Tween editing.

## Animation tools

Include:
- Onion skinning.
- Onion skin range.
- Playback controls.
- Loop playback.
- Frame-by-frame preview.
- Timeline zoom.
- Timeline scrolling.
- Frame labels.
- Scene transitions.

The timeline should not be a static mockup. Editing frames and keyframes must actually modify the document and produce visible changes on the Stage.

---

# 9. Symbols and reusable objects

Implement reusable symbols.

Initial symbol categories:

- Graphic.
- Movie Clip.
- Button.

Symbols should have:
- Independent editable contents.
- Reusable instances.
- Instance names.
- Transform properties.
- Instance-level properties.
- Symbol-level editing.
- Nested symbols where supported.

A Movie Clip should support independent playback.

A Button should support interaction states such as:
- Up.
- Over.
- Down.
- Disabled.

Keep the symbol model independent of HaxeFlixel.

---

# 10. Library and asset management

Implement a project Library.

It should manage:
- Symbols.
- Images.
- Audio.
- Fonts.
- Imported assets.
- Reusable components.
- Other project resources.

Support:
- Import.
- Delete.
- Rename.
- Preview.
- Search.
- Sorting.
- Folders.
- Drag and drop onto the Stage.
- Asset replacement.
- Missing asset warnings.

Initially support common image formats, including PNG, JPEG, SVG where feasible, and audio formats supported by the runtime.

Keep the asset importer extensible so plugins can introduce additional formats.

---

# 11. Scenes

A project should support multiple scenes.

Each scene should have:
- Its own Stage content.
- Its own Timeline.
- Its own layers.
- Its own objects.
- Its own animation data.
- Optional scene-specific scripts.

Implement:
- Create scene.
- Delete scene.
- Rename scene.
- Duplicate scene.
- Reorder scenes.
- Switch scenes.
- Scene preview.
- Scene navigation.

Allow scene transitions through the runtime API.

---

# 12. Properties panel

The Properties panel should change based on the current selection.

For example:

**No selection**
- Document dimensions.
- Frame rate.
- Background color.
- Document settings.

**Vector object**
- Position.
- Size.
- Rotation.
- Fill.
- Stroke.
- Opacity.

**Text object**
- Text.
- Font.
- Size.
- Weight.
- Alignment.
- Color.

**Symbol instance**
- Instance name.
- Symbol reference.
- Position.
- Scale.
- Rotation.
- Alpha.

**Frame or layer**
- Relevant timeline properties.

Changes made in Properties must update the document and Stage immediately.

---

# 13. Scripting architecture

Haxe and Luau must be first-class scripting languages.

Both must interact with a shared Flash: Reborn Runtime API.

Do not implement two unrelated APIs.

Create a language-independent runtime interface for common functionality:

- Scene access.
- Object access.
- Object creation where permitted.
- Transform manipulation.
- Animation playback.
- Timeline access where appropriate.
- Input.
- Keyboard.
- Mouse.
- Controllers.
- Audio.
- Events.
- Timers.
- Collision detection.
- Game state.
- Asset access.
- Scene transitions.
- Debug logging.

## Haxe

Haxe is the primary scripting language.

Use the Haxe compiler and HaxeFlixel runtime.

Provide:
- Script files.
- Script editor integration.
- Syntax highlighting.
- Error reporting.
- Build integration.
- Runtime execution.
- Project API bindings.
- Documentation.

## Luau

Use hxluau to provide Luau compatibility.

Provide:
- Luau scripts.
- Runtime bindings.
- Script execution.
- Error reporting.
- Project API access.
- Script debugging hooks where feasible.

Verify the actual capabilities and target limitations of hxluau.

Do not claim that every target supports embedded Luau until tested.

## Mixed scripting

A project must be able to use both languages.

For example:
- One object can use Haxe.
- Another object can use Luau.
- A third object can use visual scripting.

They must communicate through the shared runtime API and event system.

---

# 14. Visual scripting

Implement three visual scripting approaches.

These are separate editing experiences, not three names for the same editor.

However, they must share a common intermediate representation and runtime API.

## A. Block scripting

A Scratch-inspired programming interface.

Requirements:
- Drag-and-drop blocks.
- Categories.
- Block snapping.
- Nested blocks.
- Variables.
- Conditions.
- Loops.
- Events.
- Functions.
- Operators.
- Object actions.
- Animation actions.

Provide a usable block workspace and execution pipeline.

## B. Node scripting

A Blueprint-inspired node graph.

Requirements:
- Nodes.
- Input pins.
- Output pins.
- Connections.
- Execution flow.
- Data flow.
- Variables.
- Functions.
- Events.
- Branches.
- Loops.
- Math.
- Object references.
- Runtime actions.

Support zooming, panning, node selection, node creation, connection editing, and graph validation.

## C. Event/Behavior scripting

A Construct-style event sheet.

Use condition/action logic.

Example:

```text
EVENT: On Start
    ACTION: Set Player Speed = 200

EVENT: Keyboard Right is Pressed
    ACTION: Move Player Right

EVENT: Collision(Player, Enemy)
    ACTION: Destroy Enemy
    ACTION: Add 1 to Score
```

Requirements:
- Event rows.
- Conditions.
- Actions.
- Nested conditions.
- Sub-events.
- Variables.
- Object selection.
- Event groups.
- Event ordering.
- Runtime execution.

## Shared intermediate representation

Create a common Script IR.

The visual systems should compile or translate into this shared representation.

Where practical, support conversions between visual scripting formats.

Do not promise lossless conversion when one visual system contains constructs that another cannot represent.

Also do not require arbitrary Haxe or Luau code to be automatically converted into a visual graph.

## Development priority

Implement visual scripting in this order:

1. Event/Behavior scripting.
2. Block scripting.
3. Node scripting.
4. Shared IR and supported conversion workflows.

Do not create three incomplete editors simultaneously.

---

# 15. Runtime and HaxeFlixel integration

HaxeFlixel is the default runtime framework.

It should provide the execution backend for projects, including:
- 2D rendering.
- Sprites.
- Animation.
- Input.
- Audio.
- Cameras.
- Collision.
- Physics integration where appropriate.
- Game states.
- Scene execution.

However, Flash: Reborn owns its own document and scene representation.

Create a translation layer that converts Flash: Reborn documents into runtime objects.

For example:

```text
Flash: Reborn Document
        |
        v
Document Validation
        |
        v
Runtime Conversion Layer
        |
        v
Haxe / HaxeFlixel Backend
        |
        v
Executable Project
```

Do not expose HaxeFlixel internal types as the public document format.

The Studio should be able to:
- Start project preview.
- Stop preview.
- Restart preview.
- Report runtime errors.
- Send relevant debugging information back to the editor.

Keep the runtime separate enough that alternative backends can be introduced later.

---

# 16. Plugin architecture

Create a proper plugin system.

Plugins should be able to extend Flash: Reborn without requiring modifications to the core source.

Support plugin contributions such as:

- Custom tools.
- Custom panels.
- Custom inspectors.
- Custom asset importers.
- Custom exporters.
- Custom runtime components.
- Custom scripting APIs.
- Custom visual scripting nodes and blocks.
- Custom file format integrations.
- Editor commands.
- Menus and toolbars.

Provide a plugin manifest with:
- Name.
- ID.
- Version.
- Author.
- Description.
- Required Flash: Reborn version.
- Dependencies.
- Entry points.
- Permissions.

Potential plugin technologies:
- Haxe.
- Luau.
- Native C++.

Native plugins should use a stable C ABI boundary rather than depending on unstable C++ ABI details across compilers.

Design the plugin API with versioning.

Do not execute untrusted plugins without appropriate security boundaries and user consent.

Provide a basic plugin manager in Studio.

---

# 17. Importing and exporting

Create an extensible import/export system.

## Import

Support:
- PNG.
- JPEG.
- SVG where feasible.
- Audio.
- Fonts.
- Supported media files.
- Project packages.

Design importer interfaces so new formats can be added through plugins.

## Export

The publishing system should eventually support:

- Windows desktop.
- Linux desktop.
- macOS desktop.
- Web.
- Android.
- iOS.

Use the Haxe/OpenFL/Lime ecosystem and HaxeFlixel for the default export pipeline.

Each target must have its own build configuration and dependency validation.

The exporter should report:
- Missing dependencies.
- Unsupported features.
- Script compilation errors.
- Asset errors.
- Target-specific limitations.

Do not pretend that an export succeeded when it did not.

SWF interoperability/export may be investigated as a later, independently implemented feature. Do not use Adobe proprietary code or claim compatibility that has not been demonstrated.

---

# 18. Debugging

Provide a debugging workflow.

Requirements:
- Runtime console.
- Error messages.
- Warnings.
- Script stack traces where available.
- Project build output.
- Preview controls.
- Debug logging.
- Object inspection where practical.
- Breakpoints where supported.
- Variable inspection where supported.

Errors should identify the relevant script, scene, object, or asset whenever possible.

Do not silently swallow runtime errors.

---

# 19. Undo, redo, and editing reliability

Editing reliability is essential.

Implement a centralized command/transaction system for document changes.

It should support:
- Undo.
- Redo.
- Grouped actions.
- Selection changes where appropriate.
- Transform operations.
- Timeline edits.
- Drawing operations.
- Object creation/deletion.
- Property modifications.

Avoid implementing separate incompatible undo systems in each panel.

Document modifications should be safe and consistent.

---

# 20. User experience requirements

The application should feel responsive.

Prioritize:
- Fast startup.
- Efficient rendering.
- Low idle resource usage.
- Responsive Stage interaction.
- Smooth Timeline scrolling.
- Efficient asset previews.
- Reliable saving.
- Useful error messages.

Avoid unnecessary Electron dependencies.

Avoid requiring users to run a collection of unrelated services just to open and edit a project.

Keep the core Studio application native.

Use background tasks for expensive operations such as importing, compiling, and exporting.

Do not block the entire UI during long-running operations.

---

# 21. Development strategy

This project is large. Do not attempt to implement every subsystem in one giant, untested change.

Work in substantial, coherent development batches.

Before implementing:

1. Inspect the existing repository.
2. Identify existing code and functionality.
3. Check available compiler and dependency versions.
4. Identify incomplete implementations.
5. Create an architecture and dependency plan.
6. Record the plan in `docs/ARCHITECTURE.md`.
7. Begin implementation.

Do not overwrite existing working functionality without a reason.

Do not generate thousands of lines of disconnected placeholder code.

## Phase 1 — Foundation

Build:
- Xmake project.
- C++23 core.
- Qt 6 Studio application.
- Main window.
- Dockable workspace.
- Project creation and opening.
- Versioned document model.
- Save and load.
- Basic Stage.
- Basic object model.
- Undo/redo foundation.

**Milestone:** A user can create a project, add objects to the Stage, edit their properties, save, close, reopen, and retain the same document.

## Phase 2 — Timeline and animation

Build:
- Timeline UI.
- Layers.
- Frames.
- Keyframes.
- Blank keyframes.
- Frame editing.
- Playback.
- Basic interpolation.
- Onion skinning.
- Animation preview.

**Milestone:** A user can create a simple frame-based animation and play it back.

## Phase 3 — Drawing and assets

Build:
- Vector drawing tools.
- Selection and transformation.
- Fills and strokes.
- Text.
- Asset importing.
- Library.
- Symbols.
- Symbol instances.

**Milestone:** A user can create a complete animated scene using imported and drawn assets.

## Phase 4 — Runtime

Build:
- Haxe project integration.
- HaxeFlixel runtime backend.
- Document-to-runtime conversion.
- Runtime preview.
- Basic input.
- Object animation.
- Audio support.
- Runtime error reporting.

**Milestone:** A saved Flash: Reborn project can execute through the runtime.

## Phase 5 — Scripting

Build:
- Haxe scripting.
- Shared runtime API.
- Script editor integration.
- Luau integration through hxluau.
- Script execution.
- Script errors.
- Mixed-language project support where supported.

**Milestone:** Haxe and Luau scripts can interact with project objects through the same public API.

## Phase 6 — Visual scripting

Implement:
1. Event/Behavior editor.
2. Shared Script IR.
3. Block editor.
4. Node editor.
5. Conversion between compatible visual representations.

**Milestone:** Users can build working interactive projects without writing conventional code.

## Phase 7 — Publishing

Build:
- `.fbrpkg` packaging.
- Build configuration.
- Desktop exporters.
- Web exporter.
- Platform validation.
- Build logs.

**Milestone:** A user can publish a working project for at least one supported desktop platform.

## Phase 8 — Plugins and ecosystem

Build:
- Plugin API.
- Plugin manager.
- Example plugins.
- Custom tools.
- Custom importers.
- Custom exporters.
- Documentation.

**Milestone:** An external developer can create and install a functional plugin without modifying the Studio source.

## Phase 9 — Polish and expansion

Work on:
- Performance.
- UI polish.
- Advanced animation.
- Better text editing.
- Advanced vector tools.
- Additional runtime features.
- Mobile support.
- Web improvements.
- Additional exporters.

Do not move on to a milestone simply because its directories and classes exist. It must meet its acceptance criteria.

---

# 22. Testing and quality requirements

Write real tests.

At minimum:

### Core tests
- Project creation.
- Serialization.
- Deserialization.
- Schema validation.
- Asset references.
- Document migration.
- Undo/redo.

### Animation tests
- Frame insertion/deletion.
- Keyframe behavior.
- Property interpolation.
- Easing.
- Playback state.

### Runtime tests
- Document conversion.
- Object creation.
- Scene transitions.
- Script execution.
- Input events.

### Visual scripting tests
- IR generation.
- Event execution.
- Block compilation.
- Node graph validation.

### Export tests
- Target configuration.
- Asset packaging.
- Script compilation.
- Build failure handling.

Keep examples in the repository.

Examples should include:
- A basic animation.
- A character animation.
- An interactive button.
- A simple platformer.
- A project using Haxe.
- A project using Luau.
- A project using event scripting.

---

# 23. Documentation

Maintain useful documentation throughout development.

Required documents:

- `README.md`
- `docs/ARCHITECTURE.md`
- `docs/BUILDING.md`
- `docs/PROJECT_FORMAT.md`
- `docs/RUNTIME.md`
- `docs/SCRIPTING.md`
- `docs/VISUAL_SCRIPTING.md`
- `docs/PLUGINS.md`
- `docs/EXPORTING.md`
- `docs/ROADMAP.md`

Document actual implementation, not imagined functionality.

Clearly distinguish:
- Implemented.
- Partially implemented.
- Planned.
- Unsupported.

Include build instructions for Linux, Windows, and macOS.

---

# 24. Engineering rules

Follow these rules throughout the project:

1. Write maintainable, modular C++23.
2. Use Qt 6 Widgets for the desktop UI.
3. Use Xmake as the primary native build system.
4. Keep Haxe compilation separate but integrated.
5. Use HaxeFlixel as the default execution backend.
6. Use hxluau for Luau integration, respecting its actual platform limitations.
7. Keep the Flash: Reborn document format framework-independent.
8. Keep visual scripting systems separate at the UI level but unified through Script IR.
9. Use a shared scripting/runtime API.
10. Keep plugin interfaces versioned.
11. Avoid unnecessary dependencies.
12. Avoid placeholder implementations presented as finished features.
13. Avoid excessive abstraction before it provides value.
14. Write tests for important functionality.
15. Never silently ignore failures.
16. Do not break working functionality to make a new feature easier.
17. Update documentation when architecture or behavior changes.
18. Prefer a complete, working vertical slice over a large collection of empty subsystems.

Use clear names, sensible file organization, and straightforward code.

Do not add artificial AI-generated comments that merely restate what the code does.

---

# 25. Initial execution instructions

Start by auditing the repository.

Determine:
- Whether a project already exists.
- Which dependencies are installed.
- Whether Qt 6 Widgets is available.
- Whether Xmake can configure and build the project.
- Whether Haxe is installed.
- Whether HaxeFlixel can be resolved.
- Whether hxluau is available for the selected Haxe target.
- Which tests and examples already exist.

Then produce a concise implementation plan.

After the audit, **start implementing Phase 1 immediately**.

Do not stop after writing documentation or architecture diagrams.

Create the actual application, configure the build, compile it, run tests, and fix the errors you encounter.

If a dependency is missing, investigate the appropriate installation or integration path instead of silently replacing the selected technology.

Do not ask for confirmation on architectural decisions already specified in this brief.

If a requirement cannot be implemented immediately, document the limitation, establish a clean interface for it, and continue with the highest-priority working functionality.

At the end of each development batch, report:

1. What was implemented.
2. Which files were created or changed.
3. Which features are actually functional.
4. Build and test results.
5. Known limitations.
6. The next concrete implementation batch.

Keep working in substantial, coherent batches until the project reaches a usable milestone.

---

# Final objective

Build **Flash: Reborn** into a genuinely usable, cross-platform multimedia authoring ecosystem.

A creator should eventually be able to:

1. Open Flash: Reborn Studio.
2. Create a new project.
3. Draw vector graphics on the Stage.
4. Import assets into the Library.
5. Create layers and keyframes in the Timeline.
6. Animate objects using tweens.
7. Create reusable symbols.
8. Organize content into scenes.
9. Add Haxe or Luau scripts.
10. Build behavior using blocks, nodes, or event sheets.
11. Preview the project.
12. Debug it.
13. Export it as a distributable application.

The defining principle is:

**Flash: Reborn should preserve the creative freedom of classic Flash while providing a modern, extensible, cross-platform foundation for animation and interactive game development.**

Build the real product, not a mockup of the product.
