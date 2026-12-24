#pragma once

// Versioned C ABI for native Flash: Reborn plugins.
//
// A plugin is a shared library with a manifest (plugin.json) in the same folder.
// Every struct starts with its byte size so the host and plugin can reject
// mismatched builds. Entry point symbol: fbr_plugin_entry.

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FBR_PLUGIN_API_VERSION 1u
#define FBR_PLUGIN_ENTRY_SYMBOL "fbr_plugin_entry"

#if defined(_WIN32)
#define FBR_PLUGIN_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#define FBR_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#define FBR_PLUGIN_EXPORT
#endif

typedef void (*FbrPluginCommandCallback)(void);

typedef struct FbrPluginHost {
    uint32_t struct_size;
    void (*log_message)(const char* message);
    void (*register_command)(const char* id, const char* label, const char* shortcut, FbrPluginCommandCallback callback);
    const char* (*host_version)(void);
} FbrPluginHost;

typedef struct FbrPluginInfo {
    uint32_t struct_size;
    uint32_t api_version;
    const char* id;          // must match the manifest id
    const char* name;
    const char* version;
    const char* description;
    const char* author;
    const char* permissions; // comma separated: commands, menu, importer, exporter, log
    int (*initialize)(const FbrPluginHost* host);
    void (*shutdown)(void);
    const char* (*invoke_command)(const char* command_id);
} FbrPluginInfo;

typedef const FbrPluginInfo* (*FbrPluginEntryFn)(void);

#ifdef __cplusplus
}
#endif
