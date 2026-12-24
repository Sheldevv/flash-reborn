// Reference Flash: Reborn plugin. Build target: fbr_example_plugin (xmake).
// The manager expects the shared library next to plugin.json.

#include "flashreborn/plugins/PluginApi.h"

#include <cstring>

namespace {

FbrPluginHost g_host{};

int pluginInitialize(const FbrPluginHost* host) {
    if (host) g_host = *host;
    if (g_host.log_message) g_host.log_message("Example plugin initialized");
    if (g_host.register_command) {
        g_host.register_command("hello", "Say Hello", "", nullptr);
        g_host.register_command("ping", "Ping", "", nullptr);
    }
    return 0;
}

void pluginShutdown() {
    if (g_host.log_message) g_host.log_message("Example plugin shut down");
    g_host = FbrPluginHost{};
}

const char* pluginInvokeCommand(const char* commandId) {
    if (!commandId) return "Unknown command";
    if (std::strcmp(commandId, "hello") == 0) return "Hello from the example plugin!";
    if (std::strcmp(commandId, "ping") == 0) return "pong";
    return "Unknown command";
}

} // namespace

extern "C" FBR_PLUGIN_EXPORT const FbrPluginInfo* fbr_plugin_entry(void) {
    static const FbrPluginInfo info = {
        sizeof(FbrPluginInfo),
        FBR_PLUGIN_API_VERSION,
        "com.flashreborn.example",
        "Example Plugin",
        "1.0.0",
        "Reference native plugin for Flash: Reborn.",
        "Flash: Reborn",
        "commands,log",
        &pluginInitialize,
        &pluginShutdown,
        &pluginInvokeCommand,
    };
    return &info;
}
