#include "flashreborn/plugins/PluginManager.h"

#include "flashreborn/core/FileUtil.h"
#include "flashreborn/core/Json.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <functional>
#include <memory>
#endif

namespace fbr::plugins {

namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return std::string();
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

#ifdef _WIN32
std::string sharedLibraryName(const std::string& base) { return base + ".dll"; }
#elif defined(__APPLE__)
std::string sharedLibraryName(const std::string& base) { return "lib" + base + ".dylib"; }
#else
std::string sharedLibraryName(const std::string& base) { return "lib" + base + ".so"; }
#endif

} // namespace

struct PluginManager::Impl {
    struct LoadedLibrary {
        void* handle = nullptr;
        const FbrPluginInfo* info = nullptr;
    };

    std::vector<fs::path> searchPaths;
    std::vector<PluginRecord> records;
    std::vector<LoadedLibrary> libraries; // parallel to records
    std::function<void(const std::string&)> logger;
    std::string loadingPluginId;
};

namespace {

PluginManager* g_trampolineManager = nullptr;

void hostLogTrampoline(const char* message) {
    if (g_trampolineManager && message) g_trampolineManager->hostLog(message);
}

void hostRegisterCommandTrampoline(const char* id, const char* label, const char* shortcut, FbrPluginCommandCallback) {
    if (g_trampolineManager && id) {
        g_trampolineManager->hostRegisterCommand(id, label ? label : "", shortcut ? shortcut : "");
    }
}

const char* hostVersionTrampoline() {
    static const std::string version = PluginManager::hostVersion();
    return version.c_str();
}

} // namespace

PluginManager::PluginManager() : impl_(std::make_unique<Impl>()) {}

PluginManager::~PluginManager() { unloadAll(); }

void PluginManager::addDefaultSearchPaths(const fs::path& appDir) {
    if (const char* env = std::getenv("FBR_PLUGIN_DIR"); env && *env) {
        addSearchPath(fs::path(env));
    }
    addSearchPath(fs::current_path() / "plugins");
    if (!appDir.empty()) addSearchPath(appDir / "plugins");
    const fs::path userDir = fileutil::userPluginsDir();
    if (!userDir.empty()) addSearchPath(userDir);
}

void PluginManager::addSearchPath(const fs::path& dir) {
    if (dir.empty()) return;
    std::error_code ec;
    fs::path normalized = fs::weakly_canonical(dir, ec);
    if (normalized.empty()) normalized = dir;
    if (std::find(impl_->searchPaths.begin(), impl_->searchPaths.end(), normalized) == impl_->searchPaths.end()) {
        impl_->searchPaths.push_back(normalized);
    }
}

const std::vector<fs::path>& PluginManager::searchPaths() const { return impl_->searchPaths; }

int PluginManager::scan() {
    unloadAll();
    impl_->records.clear();
    impl_->libraries.clear();
    std::error_code ec;
    for (const fs::path& root : impl_->searchPaths) {
        if (!fs::is_directory(root, ec)) continue;
        std::vector<fs::path> manifests;
        const fs::path direct = root / "plugin.json";
        if (fs::is_regular_file(direct, ec)) manifests.push_back(direct);
        for (const auto& entry : fs::directory_iterator(root, ec)) {
            if (!entry.is_directory(ec)) continue;
            const fs::path candidate = entry.path() / "plugin.json";
            if (fs::is_regular_file(candidate, ec)) manifests.push_back(candidate);
        }
        std::sort(manifests.begin(), manifests.end());
        for (const fs::path& manifestPath : manifests) {
            PluginRecord record;
            record.manifestPath = manifestPath;
            record.manifestDir = manifestPath.parent_path();
            auto text = fileutil::readText(manifestPath);
            if (!text) {
                record.status = "Error: manifest cannot be read";
                record.error = record.status;
                record.id = manifestPath.parent_path().filename().string();
                record.name = record.id;
                impl_->records.push_back(record);
                impl_->libraries.push_back({});
                continue;
            }
            std::string parseError;
            auto json = Json::parse(*text, &parseError);
            if (!json || !json->isObject()) {
                record.id = manifestPath.parent_path().filename().string();
                record.name = record.id;
                record.status = "Error: invalid manifest JSON";
                record.error = record.status + (parseError.empty() ? std::string() : " (" + parseError + ")");
                impl_->records.push_back(record);
                impl_->libraries.push_back({});
                continue;
            }
            const Json& obj = *json;
            record.id = obj.value("id").toString();
            record.name = obj.value("name").toString(record.id);
            record.version = obj.value("version").toString("0.0.0");
            record.description = obj.value("description").toString();
            record.author = obj.value("author").toString();
            record.library = obj.value("library").toString();
            record.apiVersion = obj.value("apiVersion").toInt(FBR_PLUGIN_API_VERSION);
            const Json& perms = obj.value("permissions");
            if (perms.isArray()) {
                for (const Json& p : perms.items()) record.permissions.push_back(p.toString());
            }
            record.enabled = obj.value("enabled").toBool(true);
            if (record.id.empty()) {
                record.status = "Error: manifest has no id";
                record.error = record.status;
                record.id = manifestPath.parent_path().filename().string();
            } else if (record.library.empty()) {
                record.status = "Error: manifest has no library";
                record.error = record.status;
            } else {
                if (record.apiVersion != static_cast<int>(FBR_PLUGIN_API_VERSION)) {
                    record.status = "Error: unsupported API version " + std::to_string(record.apiVersion);
                    record.error = record.status;
                } else {
                    const std::string libName = sharedLibraryName(record.library);
                    const fs::path local = record.manifestDir / libName;
                    if (fs::is_regular_file(local, ec)) {
                        record.libraryPath = local;
                    } else {
                        record.status = "Error: library not found (" + libName + ")";
                        record.error = record.status;
                    }
                    if (!record.enabled && record.status.rfind("Error:", 0) != 0) record.status = "Disabled";
                }
            }
            const bool duplicate = std::any_of(impl_->records.begin(), impl_->records.end(),
                                               [&](const PluginRecord& existing) { return existing.id == record.id; });
            if (duplicate) continue;
            impl_->records.push_back(record);
            impl_->libraries.push_back({});
        }
    }
    return static_cast<int>(impl_->records.size());
}

const std::vector<PluginRecord>& PluginManager::records() const { return impl_->records; }

PluginRecord* PluginManager::find(const std::string& id) {
    for (auto& record : impl_->records) {
        if (record.id == id) return &record;
    }
    return nullptr;
}

const PluginRecord* PluginManager::find(const std::string& id) const {
    for (const auto& record : impl_->records) {
        if (record.id == id) return &record;
    }
    return nullptr;
}

bool PluginManager::setEnabled(const std::string& id, bool enabled) {
    PluginRecord* record = find(id);
    if (!record) return false;
    record->enabled = enabled;
    if (!enabled) {
        unload(id);
        if (record->status.rfind("Error:", 0) != 0) record->status = "Disabled";
        return true;
    }
    if (!record->loaded && record->status == "Disabled") record->status = "Not loaded";
    return true;
}

int PluginManager::loadEnabled() {
    int loaded = 0;
    // load() can append commands but not records, so index iteration stays valid.
    for (size_t i = 0; i < impl_->records.size(); ++i) {
        if (!impl_->records[i].enabled || impl_->records[i].loaded) continue;
        if (load(impl_->records[i].id)) ++loaded;
    }
    return loaded;
}

bool PluginManager::load(const std::string& id, std::string* error) {
    PluginRecord* record = find(id);
    if (!record) {
        if (error) *error = "Unknown plugin '" + id + "'";
        return false;
    }
    if (record->loaded) return true;
    if (record->libraryPath.empty() || !fs::exists(record->libraryPath)) {
        record->status = "Error: library not found";
        record->error = record->status;
        if (error) *error = record->error;
        return false;
    }
    auto setError = [&](const std::string& message) {
        record->status = "Error: " + message;
        record->error = record->status;
        if (error) *error = record->error;
        return false;
    };

    void* handle = nullptr;
#ifdef _WIN32
    handle = reinterpret_cast<void*>(LoadLibraryA(record->libraryPath.string().c_str()));
    if (!handle) return setError("could not open library");
    auto entry = reinterpret_cast<FbrPluginEntryFn>(GetProcAddress(reinterpret_cast<HMODULE>(handle), FBR_PLUGIN_ENTRY_SYMBOL));
#else
    handle = dlopen(record->libraryPath.string().c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* dlerr = dlerror();
        return setError(std::string("could not open library: ") + (dlerr ? dlerr : "unknown error"));
    }
    auto entry = reinterpret_cast<FbrPluginEntryFn>(dlsym(handle, FBR_PLUGIN_ENTRY_SYMBOL));
#endif
    if (!entry) {
#ifdef _WIN32
        FreeLibrary(reinterpret_cast<HMODULE>(handle));
#else
        dlclose(handle);
#endif
        return setError(std::string("entry symbol '") + FBR_PLUGIN_ENTRY_SYMBOL + "' is missing");
    }

    const FbrPluginInfo* info = entry();
    if (!info || info->struct_size < sizeof(FbrPluginInfo)) {
#ifdef _WIN32
        FreeLibrary(reinterpret_cast<HMODULE>(handle));
#else
        dlclose(handle);
#endif
        return setError("plugin returned an invalid info structure");
    }
    if (info->api_version != FBR_PLUGIN_API_VERSION) {
        return setError("plugin was built for API version " + std::to_string(info->api_version));
    }
    if (!info->initialize || !info->invoke_command) return setError("plugin is missing required callbacks");
    if (!info->id || record->id != info->id) return setError("plugin id does not match its manifest");

    record->commands.clear();
    FbrPluginHost host{};
    host.struct_size = sizeof(FbrPluginHost);
    host.log_message = &hostLogTrampoline;
    host.register_command = &hostRegisterCommandTrampoline;
    host.host_version = &hostVersionTrampoline;

    g_trampolineManager = this;
    impl_->loadingPluginId = record->id;
    const int initResult = info->initialize(&host);
    impl_->loadingPluginId.clear();
    g_trampolineManager = nullptr;
    if (initResult != 0) {
#ifdef _WIN32
        FreeLibrary(reinterpret_cast<HMODULE>(handle));
#else
        dlclose(handle);
#endif
        return setError("initialize() returned " + std::to_string(initResult));
    }

    size_t index = static_cast<size_t>(record - impl_->records.data());
    impl_->libraries[index].handle = handle;
    impl_->libraries[index].info = info;
    record->loaded = true;
    record->error.clear();
    record->status = "Loaded";
    hostLog("Plugin loaded: " + record->name + " " + record->version);
    return true;
}

void PluginManager::unload(const std::string& id) {
    PluginRecord* record = find(id);
    if (!record || !record->loaded) return;
    const size_t index = static_cast<size_t>(record - impl_->records.data());
    Impl::LoadedLibrary& lib = impl_->libraries[index];
    if (lib.info && lib.info->shutdown) {
        g_trampolineManager = this;
        impl_->loadingPluginId = record->id;
        lib.info->shutdown();
        impl_->loadingPluginId.clear();
        g_trampolineManager = nullptr;
    }
    if (lib.handle) {
#ifdef _WIN32
        FreeLibrary(reinterpret_cast<HMODULE>(lib.handle));
#else
        dlclose(lib.handle);
#endif
    }
    lib.handle = nullptr;
    lib.info = nullptr;
    record->loaded = false;
    record->status = record->enabled ? "Not loaded" : "Disabled";
}

void PluginManager::unloadAll() {
    for (size_t i = 0; i < impl_->records.size(); ++i) {
        if (impl_->records[i].loaded) unload(impl_->records[i].id);
    }
}

std::string PluginManager::invokeCommand(const std::string& pluginId, const std::string& commandId) {
    PluginRecord* record = find(pluginId);
    if (!record) return "Error: unknown plugin '" + pluginId + "'";
    if (!record->loaded) return "Error: plugin '" + record->name + "' is not loaded";
    const size_t index = static_cast<size_t>(record - impl_->records.data());
    const FbrPluginInfo* info = impl_->libraries[index].info;
    if (!info || !info->invoke_command) return "Error: plugin cannot run commands";
    const bool known = std::any_of(record->commands.begin(), record->commands.end(),
                                   [&](const PluginCommand& command) { return command.id == commandId; });
    if (!known) return "Error: unknown command '" + commandId + "'";
    const char* result = info->invoke_command(commandId.c_str());
    return result ? std::string(result) : std::string();
}

void PluginManager::setLogger(std::function<void(const std::string&)> logger) { impl_->logger = std::move(logger); }

void PluginManager::hostLog(const std::string& message) {
    if (impl_->logger) {
        impl_->logger(impl_->loadingPluginId.empty() ? message : "[" + impl_->loadingPluginId + "] " + message);
    }
}

void PluginManager::hostRegisterCommand(const std::string& id, const std::string& label, const std::string& shortcut) {
    PluginRecord* record = find(impl_->loadingPluginId);
    if (!record || id.empty()) return;
    for (auto& command : record->commands) {
        if (command.id == id) {
            command.label = label;
            command.shortcut = shortcut;
            return;
        }
    }
    record->commands.push_back(PluginCommand{id, label.empty() ? id : label, shortcut});
}

std::string PluginManager::hostVersion() { return "0.1.0"; }

} // namespace fbr::plugins
