#include "TestHarness.h"

#include "flashreborn/plugins/PluginManager.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace fbr::plugins;
namespace fs = std::filesystem;

namespace {

fs::path pluginDir() {
    if (const char* env = std::getenv("FBR_PLUGINS_DIR"); env && *env) return fs::path(env);
    const fs::path cwd = fs::current_path() / "plugins";
    if (fs::exists(cwd)) return cwd;
    const fs::path parent = fs::current_path().parent_path() / "plugins";
    if (fs::exists(parent)) return parent;
    return cwd;
}

} // namespace

FBR_TEST(scan_finds_example_manifest_without_loading) {
    PluginManager manager;
    manager.addSearchPath(pluginDir());
    const int count = manager.scan();
    CHECK(count >= 1);
    const PluginRecord* record = manager.find("com.flashreborn.example");
    REQUIRE(record != nullptr);
    CHECK_EQ(record->name, std::string("Example Plugin"));
    CHECK_EQ(record->version, std::string("1.0.0"));
    CHECK(!record->loaded);
    CHECK(record->enabled);
    REQUIRE(record->permissions.size() == 2);
    CHECK_EQ(record->permissions[0], std::string("commands"));
    CHECK_EQ(record->permissions[1], std::string("log"));
    CHECK(record->status == "Not loaded" || record->status.rfind("Error:", 0) == 0);
}

FBR_TEST(load_example_plugin_registers_and_runs_commands) {
    PluginManager manager;
    std::vector<std::string> logs;
    manager.setLogger([&](const std::string& line) { logs.push_back(line); });
    manager.addSearchPath(pluginDir());
    manager.scan();
    std::string error;
    const bool ok = manager.load("com.flashreborn.example", &error);
    if (!ok) CHECK_EQ(error, std::string("no error"));
    REQUIRE(ok);
    const PluginRecord* record = manager.find("com.flashreborn.example");
    REQUIRE(record != nullptr);
    CHECK(record->loaded);
    CHECK_EQ(record->status, std::string("Loaded"));
    REQUIRE(record->commands.size() == 2);
    bool foundHello = false;
    bool foundPing = false;
    for (const auto& command : record->commands) {
        if (command.id == "hello") {
            foundHello = true;
            CHECK_EQ(command.label, std::string("Say Hello"));
        }
        if (command.id == "ping") foundPing = true;
    }
    CHECK(foundHello);
    CHECK(foundPing);
    CHECK_EQ(manager.invokeCommand("com.flashreborn.example", "hello"), std::string("Hello from the example plugin!"));
    CHECK_EQ(manager.invokeCommand("com.flashreborn.example", "ping"), std::string("pong"));
    CHECK(manager.invokeCommand("com.flashreborn.example", "missing").rfind("Error:", 0) == 0);
    bool sawInitLog = false;
    for (const auto& line : logs) {
        if (line.find("Example plugin initialized") != std::string::npos) sawInitLog = true;
    }
    CHECK(sawInitLog);

    manager.unload("com.flashreborn.example");
    CHECK(!record->loaded);
    CHECK_EQ(manager.invokeCommand("com.flashreborn.example", "hello").rfind("Error:", 0), std::size_t(0));
    bool sawShutdownLog = false;
    for (const auto& line : logs) {
        if (line.find("Example plugin shut down") != std::string::npos) sawShutdownLog = true;
    }
    CHECK(sawShutdownLog);
}

FBR_TEST(load_enabled_and_disable_cycle) {
    PluginManager manager;
    manager.addSearchPath(pluginDir());
    manager.scan();
    const int loaded = manager.loadEnabled();
    CHECK(loaded >= 1);
    PluginRecord* record = manager.find("com.flashreborn.example");
    REQUIRE(record != nullptr);
    CHECK(record->loaded);
    // A second loadEnabled call does not reload an already loaded plugin.
    CHECK_EQ(manager.loadEnabled(), 0);
    CHECK(manager.setEnabled("com.flashreborn.example", false));
    CHECK(!record->loaded);
    CHECK_EQ(record->status, std::string("Disabled"));
    CHECK_EQ(manager.loadEnabled(), 0);
    CHECK(manager.setEnabled("com.flashreborn.example", true));
    CHECK_EQ(record->status, std::string("Not loaded"));
    CHECK(manager.load("com.flashreborn.example"));
    CHECK(record->loaded);
    CHECK(!manager.setEnabled("no.such.plugin", false));
}

FBR_TEST(missing_library_and_unknown_plugin_report_errors) {
    pluginDir();
    const fs::path root = fs::temp_directory_path() / "fbr-test-plugins";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "broken", ec);
    {
        FILE* f = std::fopen((root / "broken" / "plugin.json").string().c_str(), "wb");
        REQUIRE(f != nullptr);
        std::fputs("{\"id\":\"com.test.broken\",\"name\":\"Broken\",\"apiVersion\":1,\"library\":\"does_not_exist\"}\n", f);
        std::fclose(f);
    }
    PluginManager manager;
    manager.addSearchPath(root);
    manager.scan();
    const PluginRecord* broken = manager.find("com.test.broken");
    REQUIRE(broken != nullptr);
    CHECK(broken->status.rfind("Error:", 0) == 0);
    std::string error;
    CHECK(!manager.load("com.test.broken", &error));
    CHECK(!error.empty());
    CHECK(manager.invokeCommand("no.such.plugin", "x").rfind("Error:", 0) == 0);
    fs::remove_all(root, ec);
}

FBR_TEST_MAIN("fbr_plugins tests")
