# Plugins

Status: **Implemented** for the plugin ABI, manifest discovery, library loading,
lifecycle, command registration/invocation, permission listing, the example plugin and the
Studio Plugins dialog. **Planned**: plugin extension points beyond commands (importers,
exporters, tools, script functions, menus) and permission enforcement. **Unsupported**:
sandboxing.

## Overview

A plugin is a native shared library plus a JSON manifest in the same folder:

```text
plugins/example_plugin/
  plugin.json
  libfbr_example_plugin.so      (fbr_example_plugin.dll / .dylib on other systems)
```

Header: `include/flashreborn/plugins/PluginApi.h` (C ABI, version 1).
Manager: `include/flashreborn/plugins/PluginManager.h`, `src/plugins/PluginManager.cpp`
(no Qt dependency).
Studio UI: Help → Plugins... (`src/studio/PluginDialog.cpp`).

## C ABI (version 1)

```c
#define FBR_PLUGIN_API_VERSION 1u
#define FBR_PLUGIN_ENTRY_SYMBOL "fbr_plugin_entry"

typedef void (*FbrPluginCommandCallback)(void);

typedef struct FbrPluginHost {
    uint32_t struct_size;
    void (*log_message)(const char* message);
    void (*register_command)(const char* id, const char* label, const char* shortcut,
                             FbrPluginCommandCallback callback);
    const char* (*host_version)(void);
} FbrPluginHost;

typedef struct FbrPluginInfo {
    uint32_t struct_size;
    uint32_t api_version;
    const char* id;          // must equal the manifest id
    const char* name;
    const char* version;
    const char* description;
    const char* author;
    const char* permissions; // comma separated: commands, menu, importer, exporter, log
    int  (*initialize)(const FbrPluginHost* host);
    void (*shutdown)(void);
    const char* (*invoke_command)(const char* command_id);
} FbrPluginInfo;

typedef const FbrPluginInfo* (*FbrPluginEntryFn)(void);
```

Contract:

- The library exports `extern "C" const FbrPluginInfo* fbr_plugin_entry(void)` (visibility
  default).
- Every struct starts with `struct_size`; the host rejects an info struct smaller than it
  expects. `api_version` must equal `FBR_PLUGIN_API_VERSION`.
- `id` in the info struct must match the manifest `id`.
- `initialize(host)` is called once on load. Returning non-zero is a load failure and is
  shown in the plugin status.
- `shutdown()` is called before the library is unloaded.
- `invoke_command(command_id)` returns a NUL-terminated string with the result (shown in
  the Plugins dialog and returned by `PluginManager::invokeCommand`). It must only be
  called for commands registered by the plugin.

Host services in v1:

- `log_message(text)` — writes to the Studio console through the manager's logger
  (prefixed with the plugin id while that plugin is loading/unloading).
- `register_command(id, label, shortcut, callback)` — declares a command on the current
  plugin. The command appears in the Plugins dialog and can be invoked through
  `invoke_command`. The callback pointer is accepted but not invoked by the host in v1
  (commands run through `invoke_command`); shortcuts are display-only.
- `host_version()` — host version string (`"0.1.0"`).

## Manifest (`plugin.json`)

```json
{
  "id": "com.flashreborn.example",
  "name": "Example Plugin",
  "version": "1.0.0",
  "description": "Reference native plugin. Registers the 'hello' and 'ping' commands and writes to the Studio console.",
  "author": "Flash: Reborn",
  "apiVersion": 1,
  "library": "fbr_example_plugin",
  "permissions": ["commands", "log"],
  "enabled": true
}
```

- `id` (required), `name`, `version`, `description`, `author`.
- `apiVersion` (default 1) must match `FBR_PLUGIN_API_VERSION`; other versions are
  reported as `Error: unsupported API version N`.
- `library` (required) is the library base name. The manager resolves it to
  `lib<library>.so` (Linux), `<library>.dll` (Windows) or `lib<library>.dylib` (macOS) in
  the manifest folder. A missing library is reported as `Error: library not found`.
- `permissions` is an array of strings shown in the Studio Plugins dialog. **Permissions
  are declarative: they are listed, not enforced.** Plugins load in-process with full
  native access; there is no sandbox.
- `enabled` (default true). Disabled plugins are not loaded by `loadEnabled()`.

### Search paths

`PluginManager::addDefaultSearchPaths(appDir)` adds, in order:

1. `$FBR_PLUGIN_DIR` (when set)
2. `<current directory>/plugins`
3. `<application directory>/plugins`
4. the user plugins directory (`fileutil::userPluginsDir()`)

Each search path is scanned for `plugin.json` directly in the folder or in each immediate
subfolder. Duplicate plugin ids keep the first record found. Invalid manifests are kept as
records with `Error: ...` statuses so failures stay visible.

## Loading and lifecycle

- `scan()` reads manifests only; it does not load libraries. It unloads anything loaded
  from a previous scan and clears command lists.
- `load(id, &error)` opens the library (`dlopen(RTLD_NOW|RTLD_LOCAL)` / `LoadLibrary`),
  resolves `fbr_plugin_entry`, validates the info struct, id and API version, calls
  `initialize(&host)`, records commands, sets `loaded = true` and status `Loaded`. Any
  failure sets status `Error: ...`, fills `error`, and returns false; no failure is
  silent.
- `unload(id)` calls `shutdown()`, closes the library, clears loaded state and sets
  status `Not loaded` or `Disabled`.
- `setEnabled(id, false)` unloads the plugin and marks it `Disabled`.
- `loadEnabled()` loads every enabled record that is not loaded yet and returns the count.
- `invokeCommand(pluginId, commandId)` returns the plugin's result string, or an
  `Error: ...` string for an unknown plugin, unloaded plugin, unknown command, or missing
  callback.

The example plugin's `initialize` logs "Example plugin initialized" and registers `hello`
("Say Hello") and `ping` ("Ping"); `invoke_command("hello")` returns
`Hello from the example plugin!`, `invoke_command("ping")` returns `pong`.

## Example plugin

Source: `plugins/example_plugin/example_plugin.cpp`. Build target:
`fbr_example_plugin` (shared library, output directory `plugins/example_plugin`).

```bash
xmake -j2 fbr_example_plugin
./build/linux/x86_64/debug/test_plugins
```

`test_plugins` (4 tests) verifies against the real shared library: manifest scanning,
permissions, load, command registration, command invocation, host log capture, unload and
shutdown log, `loadEnabled` / disable / enable cycles, and error reporting for a missing
library and unknown plugins.

## Studio integration

- On startup Studio creates a `PluginManager`, connects its logger to the Console panel,
  adds the default search paths (application directory), scans and calls `loadEnabled()`.
  Loaded plugin messages (for example "Plugin loaded: Example Plugin 1.0.0") appear in the
  Console.
- **Help → Plugins...** opens `PluginDialog`: a table of plugins (name, version, status,
  permissions), tooltips with description/author/error, buttons **Load**, **Unload**,
  **Rescan**, **Close**, a command combo box that lists the selected plugin's commands and
  a **Run** button that invokes the command and shows the result. Search paths are listed
  at the bottom.
- The Plugin dialog was compiled but not exercised by hand in a desktop session.

## Limitations and planned work

- Only `commands` and `log` host services exist. `menu`, `importer`, `exporter`, `tool`
  and `script function` extension points are declared as permission names only and are
  **planned**.
- Permissions are not enforced; plugins run in-process. Sandboxing is **unsupported**.
- No plugin-provided UI, no versioned host service queries beyond `host_version`, and no
  automatic reload when a library changes on disk (use Rescan / Reload in the dialog).
- `ExporterRegistry::add` exists for adding exporters in C++, but registering exporters
  from plugins is **planned**.
