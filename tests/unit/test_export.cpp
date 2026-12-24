#include "TestHarness.h"

#include "flashreborn/core/FileUtil.h"
#include "flashreborn/document/ProjectIO.h"
#include "flashreborn/export/Exporter.h"
#include "flashreborn/scripting/VisualScriptCompile.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace fbr;
using namespace fbr::exporting;
namespace fs = std::filesystem;

namespace {

fs::path makeTempDir(const std::string& name) {
    std::error_code ec;
    fs::path dir = fs::temp_directory_path() / ("fbr-test-" + name);
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir;
}

bool writeText(const fs::path& path, const std::string& text) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return out.good();
}

bool readText(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

EventCondition condition(const std::string& type, const std::string& subject, const std::string& op = "==",
                         const std::string& value = "") {
    EventCondition c;
    c.type = type;
    c.subject = subject;
    c.op = op;
    c.value = value;
    return c;
}

EventAction action(const std::string& type, const std::string& target, const std::string& property,
                   const std::string& value) {
    EventAction a;
    a.type = type;
    a.target = target;
    a.property = property;
    a.value = value;
    a.value2 = "";
    return a;
}

// Builds a representative project and saves it with one image asset on disk.
Project buildProject(const fs::path& dir, fs::path& fbrPath) {
    Project project = makeDefaultProject("Export Test", 640, 360);
    REQUIRE(!project.scenes.empty());
    project.runtime.entrySceneId = project.scenes.front().id;

    Asset asset;
    asset.id = "asset_dot";
    asset.name = "Dot";
    asset.type = AssetType::Image;
    asset.path = "images/dot.png";
    asset.width = 8;
    asset.height = 8;
    project.assets.push_back(asset);

    ScriptFile haxe;
    haxe.id = "s1";
    haxe.name = "Spin.hx";
    haxe.language = ScriptLanguage::Haxe;
    haxe.source =
        "package project.scripts;\n\n"
        "import flashreborn.Script;\n\n"
        "class Script_s1 extends Script\n"
        "{\n"
        "\tpublic function new() { super(); }\n"
        "\toverride public function onStart():Void { log(\"export test start\"); }\n"
        "}\n";
    project.scripts.push_back(haxe);

    ScriptFile luau;
    luau.id = "l1";
    luau.name = "Move.luau";
    luau.language = ScriptLanguage::Luau;
    luau.source = "print('Move script')\n";
    project.scripts.push_back(luau);

    VisualScript sheet;
    sheet.id = "v1";
    sheet.name = "Jump Sheet";
    sheet.kind = VisualScriptKind::EventSheet;
    EventGroup group;
    group.name = "Events";
    EventRow row;
    row.conditions.push_back(condition("keyPressed", "Space"));
    row.actions.push_back(action("log", "", "", "Jump"));
    group.rows.push_back(row);
    sheet.eventSheet.groups.push_back(group);
    project.visualScripts.push_back(sheet);

    fbrPath = dir / "export-test.fbr";
    std::string error;
    const bool saved = projectio::saveProject(project, fbrPath, &error);
    if (!saved) CHECK_EQ(error, std::string("no error"));
    REQUIRE(saved);
    // Asset files live in <stem>.assets next to the project.
    REQUIRE(writeText(projectio::assetRootFor(fbrPath) / "images" / "dot.png", std::string("\x89PNG\r\n\x1a\nfake", 12)));
    return project;
}

} // namespace

FBR_TEST(web_export_generates_runtime_project_without_build) {
    const fs::path dir = makeTempDir("export-web");
    fs::path fbrPath;
    Project project = buildProject(dir, fbrPath);
    const fs::path runtime = findRuntimeTemplate();
    if (runtime.empty()) CHECK_EQ(runtime.generic_string(), std::string("runtime/haxe template found"));
    REQUIRE(!runtime.empty());

    ExportRequest request;
    request.targetId = "web";
    request.outputDir = dir / "out";
    request.fbrPath = fbrPath;
    request.runBuild = false;
    ExportResult result = exportProject(project, request);
    if (!result.ok) std::cerr << "export message: " << result.message << "\n";
    REQUIRE(result.ok);
    CHECK_EQ(result.message, std::string("Generated Haxe/Lime project (build skipped)."));
    const fs::path exportDir = dir / "out" / "Export-Test-web";
    CHECK_EQ(result.outputPath.generic_string(), exportDir.generic_string());

    CHECK(fs::is_regular_file(exportDir / "Project.xml"));
    CHECK(fs::is_regular_file(exportDir / "source" / "Main.hx"));
    CHECK(fs::is_regular_file(exportDir / "source" / "flashreborn" / "Runtime.hx"));
    CHECK(fs::is_regular_file(exportDir / "source" / "project" / "scripts" / "Script_s1.hx"));
    CHECK(fs::is_regular_file(exportDir / "assets" / "project" / "project.fbr"));
    CHECK(fs::is_regular_file(exportDir / "assets" / "project" / "assets" / "images" / "dot.png"));
    CHECK(fs::is_regular_file(exportDir / "luau" / "scripts" / "l1.luau"));
    // A stale build folder must never be copied from the template.
    CHECK(!fs::exists(exportDir / "bin"));

    std::string projectXml;
    REQUIRE(readText(exportDir / "Project.xml", projectXml));
    CHECK(projectXml.find("width=\"640\"") != std::string::npos);
    CHECK(projectXml.find("height=\"360\"") != std::string::npos);
    CHECK(projectXml.find("Export Test") != std::string::npos);

    std::string registry;
    REQUIRE(readText(exportDir / "source" / "flashreborn" / "generated" / "ScriptRegistry.hx", registry));
    CHECK(registry.find("host.add(\"s1\"") != std::string::npos);
    CHECK(registry.find("project.scripts.Script_s1") != std::string::npos);
    CHECK(registry.find("Spin.hx") != std::string::npos);
    // Luau scripts are not placed in the Haxe registry.
    CHECK(registry.find("\"l1\"") == std::string::npos);

    std::string embeddedText;
    REQUIRE(readText(exportDir / "assets" / "project" / "project.fbr", embeddedText));
    Project embedded;
    std::vector<Issue> issues;
    std::string error;
    CHECK(projectio::deserializeProject(embeddedText, embedded, &issues, &error));
    CHECK_EQ(embedded.meta.name, std::string("Export Test"));
    CHECK_EQ(embedded.scripts.size(), std::size_t(2));
    CHECK_EQ(embedded.visualScripts.size(), std::size_t(1));

    bool validatedVisual = false;
    bool warnedLuau = false;
    for (const auto& line : result.log) {
        if (line.find("Validated 1 visual script(s)") != std::string::npos) validatedVisual = true;
        if (line.find("Luau requires a native (cpp) Lime target") != std::string::npos) warnedLuau = true;
    }
    CHECK(validatedVisual);
    CHECK(warnedLuau);
}

FBR_TEST(export_reports_validation_and_target_errors) {
    const fs::path dir = makeTempDir("export-errors");
    fs::path fbrPath;
    Project project = buildProject(dir, fbrPath);

    Project broken = project;
    broken.runtime.entrySceneId = "missing-scene";
    ExportRequest request;
    request.targetId = "web";
    request.outputDir = dir / "out-broken";
    request.fbrPath = fbrPath;
    request.runBuild = false;
    ExportResult result = exportProject(broken, request);
    CHECK(!result.ok);
    CHECK(result.message.find("validation failed") != std::string::npos);
    CHECK(!fs::exists(dir / "out-broken"));

    request.targetId = "unknown-target";
    result = exportProject(project, request);
    CHECK(!result.ok);
    CHECK(result.message.find("Unknown export target") != std::string::npos);

    // A visual script with an invalid action fails validation and is reported in the log,
    // while the export itself still produces the Haxe project.
    Project badVisual = project;
    badVisual.visualScripts[0].eventSheet.groups[0].rows[0].actions[0].type = "teleport";
    request.targetId = "web";
    result = exportProject(badVisual, request);
    CHECK(result.ok);
    bool sawWarning = false;
    for (const auto& line : result.log) {
        if (line.find("Visual script 'Jump Sheet'") != std::string::npos) sawWarning = true;
    }
    CHECK(sawWarning);
}

FBR_TEST(package_export_and_unpack_roundtrip) {
    const fs::path dir = makeTempDir("export-package");
    fs::path fbrPath;
    Project project = buildProject(dir, fbrPath);

    ExportRequest request;
    request.targetId = "fbrpkg";
    request.outputDir = dir / "pkg";
    request.fbrPath = fbrPath;
    ExportResult result = exportProject(project, request);
    if (!result.ok) std::cerr << "package message: " << result.message << "\n";
    REQUIRE(result.ok);
    REQUIRE(fs::is_regular_file(result.outputPath));
    CHECK_EQ(result.outputPath.extension().string(), std::string(".fbrpkg"));

    const fs::path unpacked = dir / "unpacked" / "restored.fbr";
    std::string error;
    REQUIRE(projectio::unpackPackage(result.outputPath, unpacked, &error));
    projectio::LoadResult loaded = projectio::loadProject(unpacked);
    if (!loaded.ok) std::cerr << "load error: " << loaded.error << "\n";
    REQUIRE(loaded.ok);
    CHECK_EQ(loaded.project.meta.name, std::string("Export Test"));
    CHECK(fs::is_regular_file(projectio::assetRootFor(unpacked) / "images" / "dot.png"));
}

FBR_TEST(real_html5_build_when_enabled) {
    if (!std::getenv("FBR_REAL_BUILD")) return; // opt-in: runs haxelib/lime and takes ~30 s
    const fs::path dir = makeTempDir("export-real");
    fs::path fbrPath;
    Project project = buildProject(dir, fbrPath);
    ExportRequest request;
    request.targetId = "web";
    request.outputDir = dir / "out";
    request.fbrPath = fbrPath;
    request.runBuild = true;
    ExportResult result = exportProject(project, request);
    if (!result.ok) {
        for (const auto& line : result.log) std::cerr << "  " << line << "\n";
        std::cerr << "real build message: " << result.message << "\n";
    }
    REQUIRE(result.ok);
    CHECK(fs::is_directory(result.outputPath));
    CHECK(fs::is_regular_file(result.outputPath / "index.html"));
    CHECK(fs::is_regular_file(result.outputPath / "FlashRebornPlayer.js"));
}

FBR_TEST(examples_load_and_compile) {
    const fs::path examples = fs::current_path() / "examples";
    if (!fs::exists(examples)) {
        CHECK_EQ(examples.generic_string(), std::string("examples directory exists"));
        return;
    }
    int count = 0;
    for (const auto& entry : fs::directory_iterator(examples)) {
        if (entry.path().extension() != ".fbr") continue;
        ++count;
        projectio::LoadResult loaded = projectio::loadProject(entry.path());
        if (!loaded.ok) std::cerr << entry.path() << ": " << loaded.error << "\n";
        CHECK(loaded.ok);
        CHECK(loaded.error.empty());
        for (const auto& issue : loaded.issues) {
            if (issue.severity == Issue::Severity::Error) {
                std::cerr << entry.path() << ": " << issue.code << ": " << issue.message << "\n";
            }
            CHECK(issue.severity != Issue::Severity::Error);
        }
        CHECK(!loaded.project.scenes.empty());
        for (const auto& scene : loaded.project.scenes) {
            if (scene.layers.empty()) std::cerr << entry.path() << ": scene '" << scene.name << "' has no layers\n";
            CHECK(!scene.layers.empty());
            for (const auto& layer : scene.layers) {
                CHECK(!layer.spans.empty());
                CHECK(!layer.spans.front().objects.empty());
            }
        }
        for (const auto& script : loaded.project.visualScripts) {
            scripting::CompileResult compiled = scripting::compileVisualScript(script);
            for (const auto& error : compiled.errors) std::cerr << entry.path() << " visual '" << script.name << "': " << error << "\n";
            CHECK(compiled.ok);
        }
    }
    CHECK(count >= 7);
}

FBR_TEST_MAIN("fbr_export tests")
