#pragma once

#include "flashreborn/plugins/PluginApi.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fbr::plugins {

namespace fs = std::filesystem;

struct PluginCommand {
    std::string id;
    std::string label;
    std::string shortcut;
};

struct PluginRecord {
    fs::path manifestDir;
    fs::path manifestPath;
    fs::path libraryPath;
    std::string id;
    std::string name;
    std::string version;
    std::string description;
    std::string author;
    std::string library;
    int apiVersion = 0;
    std::vector<std::string> permissions;
    bool enabled = true;
    bool loaded = false;
    std::string status = "Not loaded"; // Not loaded | Loaded | Disabled | Error: ...
    std::string error;
    std::vector<PluginCommand> commands;
};

// Discovers plugins from manifests, validates API versions, loads native libraries
// on demand, and keeps failures visible in the record status. The manager has no
// Qt dependency; Studio shows it through PluginDialog.
class PluginManager {
public:
    PluginManager();
    ~PluginManager();

    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;

    // Default search paths: $FBR_PLUGIN_DIR, ./plugins, <appDir>/plugins, user plugins dir.
    void addDefaultSearchPaths(const fs::path& appDir = fs::path());
    void addSearchPath(const fs::path& dir);
    const std::vector<fs::path>& searchPaths() const;

    // Reads manifests. Does not load libraries. Returns the number of records found.
    int scan();
    const std::vector<PluginRecord>& records() const;
    PluginRecord* find(const std::string& id);
    const PluginRecord* find(const std::string& id) const;

    bool setEnabled(const std::string& id, bool enabled);
    // Loads all records that are enabled and not loaded yet. Returns the count loaded.
    int loadEnabled();

    bool load(const std::string& id, std::string* error = nullptr);
    void unload(const std::string& id);
    void unloadAll();

    // Runs a command registered by a loaded plugin and returns its result string.
    std::string invokeCommand(const std::string& pluginId, const std::string& commandId);

    void setLogger(std::function<void(const std::string&)> logger);

    // Host callbacks (called through the C trampolines while a plugin initializes).
    void hostLog(const std::string& message);
    void hostRegisterCommand(const std::string& id, const std::string& label, const std::string& shortcut);
    static std::string hostVersion();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fbr::plugins
