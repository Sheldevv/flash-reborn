# Exporting

Status labels: **Implemented**, **Partial**, **Planned**, **Unsupported**.

Two exporters ship in `src/export/Exporters.cpp` behind `include/flashreborn/export/Exporter.h`:

1. **Haxe / HaxeFlixel (Lime)** (`id: "haxe-flixel"`) — generates a complete Haxe/Lime
   project from the bundled runtime template and optionally runs `lime build`.
2. **`.fbrpkg` package** (`id: "fbrpkg"`) — ZIP archive with the project and assets.

## API

```cpp
struct ExportRequest {
    std::string targetId;      // id from project.exportConfig.targets, or "fbrpkg"
    fs::path outputDir;        // directory that receives the export
    fs::path fbrPath;          // saved project file (used for its asset folder)
    fs::path assetSourceDir;   // optional asset root override
    bool runBuild = true;      // run the Lime build after generating files
    std::string runtimeDir;    // optional override for the runtime/haxe template
};

struct ExportResult {
    bool ok;
    std::string message;
    std::vector<std::string> log;
    fs::path outputPath;       // export folder, built output folder, or package path
};

ExportResult exportProject(const Project& project, const ExportRequest& request);
```

`exportProject`:

1. Validates the project (`projectio::validate`) using `assetSourceDir` or the folder of
   `fbrPath` as asset root. Validation errors stop the export and are copied to the log;
   warnings are logged and export continues.
2. Selects the exporter: `"fbrpkg"` → package exporter; any other id must match an export
   target in `project.exportConfig.targets`, then `ExporterRegistry::forTarget(target)`.
   Unknown target id → `Unknown export target '<id>'.` and `ok = false`.
3. Runs the exporter.

`ExporterRegistry` holds exporters by id; `ExporterRegistry::add` lets C++ code add more
exporter implementations (selected by `supports(target)`). Built-ins are registered in the
registry constructor.

`findRuntimeTemplate(overrideDir)` locates the Haxe template (`Project.xml` and
`source/Main.hx`) in this order: `overrideDir`, `$FBR_RUNTIME_DIR`, `<cwd>/runtime/haxe`,
`<cwd>/../runtime/haxe`, `<cwd>/../../runtime/haxe`. When none is found the export fails
with a clear message.

## Built-in export targets

`makeDefaultProject` creates these targets in `project.exportConfig.targets`:

| Target id | Platform | Architecture | Enabled | Lime target |
| --- | --- | --- | --- | --- |
| `windows-x86_64` | windows | x86_64 | yes | `windows` |
| `linux-x86_64` | linux | x86_64 | yes | `linux` |
| `linux-aarch64` | linux | arm64 | yes | `linux` |
| `macos-x86_64` | macos | x86_64 | yes | `macos` |
| `macos-arm64` | macos | arm64 | yes | `macos` |
| `web` | web | any | yes | `html5` |
| `android-arm64` | android | arm64 | no | `android` |
| `ios-arm64` | ios | arm64 | no | `ios` |

The exporter's `supports()` accepts these six platforms. The Lime target comes from the
target's `platform`, not its id.

## Haxe/Lime export pipeline

Output folder: `<outputDir>/<safeFileStem(project.meta.name)>-<platform>` (for example
`Export-Test-web`). Steps:

1. **Runtime template** — copies `runtime/haxe/source/**` and reads `runtime/haxe/Project.xml`.
   Build output (`bin`), VCS folders and `assets` are never copied from the template.
   `Project.xml` is rewritten: `<window width=... height=... fps="60" background="#1e1e1e" />`
   and `<app title="..." file="FlashRebornPlayer" ... />` are replaced using
   `runtime.viewportWidth/Height` (if ≥ 64) or the entry scene size, and
   `runtime.windowTitle` or `project.meta.name`.
2. **Project and assets** — writes the serialized project to
   `<export>/assets/project/project.fbr` and copies each asset listed in
   `project.assets` from the asset root to `<export>/assets/project/assets/<path>`. Missing
   files are not fatal for the Haxe export: a warning is logged
   (`Warning: asset file missing, not embedded: <path>`), and the runtime logs missing
   bitmaps. The log reports `Embedded N asset file(s) of M.`
3. **Haxe scripts** — for each `project.scripts[]` with language `haxe`:
   - writes `source/project/scripts/Script_<id>.hx` from `script.source`;
   - if the source does not declare `class Script_<id>`, logs a warning;
   - writes `source/flashreborn/generated/ScriptRegistry.hx` with
     `host.add("<id>", new project.scripts.Script_<id>(), "<name>", "<selfName>")`
     where `selfName` resolves `targetObjectId` to an object name (falling back to the
     raw value when it is already a name).
   Logs `Exported N Haxe script(s).`
4. **Luau scripts** — writes each Luau script to `<export>/luau/scripts/<id>.luau`; if any
   exist, copies `runtime/luau` → `<export>/luau/runtime` and `runtime/shared` →
   `<export>/luau/shared`, and logs that Luau requires a native (cpp) Lime target with
   hxluau and is unavailable in HTML5.
5. **Visual scripts** — compiles every visual script with the C++ Script IR compiler for
   validation. Compile errors are written to the log (`Visual script '<name>': ...`) and
   counted in a warning. On success logs `Validated N visual script(s) against the Script IR
   compiler.` The exported Haxe player does not execute visual scripts yet (see
   `RUNTIME.md`).
6. **Lime build** (when `runBuild` is true) — runs
   `cd <export> && haxelib run lime build <limeTarget> > build.log 2>&1`.
   - Success: `ok = true`, `outputPath = <export>/bin/html5/bin` for web, otherwise
     `<export>/bin/<limeTarget>`.
   - Failure: `ok = false`, message says the project was generated but the Lime build
     failed and points to `build.log`; the last 8 lines of the build log are added to the
     log. Failures are never reported as success.
   - With `runBuild = false`: `ok = true`, message
     `Generated Haxe/Lime project (build skipped).`, and `outputPath` is the export folder.

### Verification

- `tests/unit/test_export.cpp` (`test_export`, 5 tests) verifies the no-build export
  (files, `Project.xml` size/title, registry entries, embedded project round trip, asset
  copy, Luau copy, validation log lines), validation/target errors, bad visual script
  warnings, `.fbrpkg` round trip, examples loading/compiling, and an opt-in real build.
- **Real HTML5 build verified once** with `FBR_REAL_BUILD=1 ./build/linux/x86_64/debug/test_export`:
  the generated export built with Lime and produced `bin/html5/bin/index.html` and
  `FlashRebornPlayer.js`.
- **Native targets (Windows, macOS, Linux desktop, Android, iOS) are not verified.**
  Projects are generated and mapped to Lime targets, but no native Lime build was run in
  this environment; they need the corresponding Lime/hxcpp toolchains.
- The exported HTML5 player was not opened in a browser during verification (only built).

## `.fbrpkg` package export

Triggered by `request.targetId = "fbrpkg"` (Studio: File → Save Package (.fbrpkg)... or
the Package toolbar button). It requires a saved project (`fbrPath` must exist and be
readable with its asset folder).

- Requires every asset file to exist: validation runs with
  `missingAssetFileIsError = true`. Missing files fail packaging with the validation
  summary.
- Writes `<outputDir>/<safeFileStem(meta.name)>.fbrpkg` using the internal stored-ZIP
  writer with `manifest.json`, `project.fbr` and `assets/<path>` entries.
- `outputPath` is the package file. See `PROJECT_FORMAT.md` for the package layout and
  `unpackPackage`.
- Verified by `test_core` and `test_export` (package → unpack → load, assets restored).

## Command line (`fbr_cli`)

The `fbr_cli` target is a small console front end over the same exporter API. Run it from
the repository root so it finds `runtime/haxe` (or pass `--runtime <dir>`).

```bash
fbr_cli export <project.fbr> --target <target-id> --out <directory> [--no-build] [--runtime <dir>]
fbr_cli validate <project.fbr>
fbr_cli package <project.fbr> [--out <directory>]
```

- `export` uses the id from `project.exportConfig.targets` (`web`, `linux-x86_64`,
  `windows-x86_64`, `macos-arm64`, ...) or `fbrpkg`; without `--target` it uses the
  project's default target. It runs `haxelib run lime build` unless `--no-build` is given.
  The default output folder is `<project folder>/dist`.
- `validate` loads the project, prints issues and exits non-zero on errors.
- `package` writes `<Name>.fbrpkg` into the project folder (or `--out`).

The CI workflow uses `fbr_cli export examples/haxe_script.fbr --target web` to produce the
web player release artifact.

## Studio export UI

- **File → Export Project...** (Ctrl+E) or toolbar **Export...** opens a dialog with:
  target combo (all project targets), output folder (with Browse), and a checkbox "Run
  Lime build after generating (web/html5 works with the bundled toolchain)". Before
  opening, the project is saved (Save As is offered for unsaved projects).
- The export runs **synchronously on the UI thread** while the dialog blocks; when done a
  message box shows the result, the log lines are written to the Console panel, and the
  last export folder is remembered in `QSettings("lastExportDir")`.
- **File → Save Package (.fbrpkg)...** / toolbar **Package** saves the project if needed and
  packages it into the project folder, then reports the result in a message box and the
  Console.
- **Debug → Validate Project** runs `projectio::validate` and displays errors/warnings in
  the Console.
- Background export jobs with progress/cancel are **planned**.

## Limitations

- `fbr_studio` itself has no CLI export flag; use `fbr_cli` for command-line export. The
  CLI runs synchronously and has no progress/cancel output.
- `.fbrpkg` ZIP entries are stored (no compression).
- Export targets' `settings` map is preserved in the project file but not consumed by the
  built-in exporter yet.
- Plugin-provided exporters are **planned**.
