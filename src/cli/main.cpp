// Flash: Reborn command line: validate projects, export targets (including the
// Haxe/Lime build), and write .fbrpkg packages without starting Studio.

#include "flashreborn/document/ProjectIO.h"
#include "flashreborn/export/Exporter.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace {

void printUsage() {
    std::printf(
        "Flash: Reborn command line\n"
        "\n"
        "Usage:\n"
        "  fbr_cli validate <project.fbr>\n"
        "  fbr_cli export <project.fbr> --target <target-id> --out <directory> [--no-build] [--runtime <dir>]\n"
        "  fbr_cli package <project.fbr> [--out <directory>]\n"
        "\n"
        "Export targets are the ids in the project export settings: web, linux-x86_64,\n"
        "linux-aarch64, windows-x86_64, macos-x86_64, macos-arm64, android-arm64, ios-arm64,\n"
        "or 'fbrpkg' for a package. Without --target, export uses the project default target.\n"
        "Without --out, export writes to <project folder>/dist and package writes to the\n"
        "project folder. --no-build generates the Haxe/Lime project without running Lime.\n");
}

void printIssues(const fbr::projectio::LoadResult& loaded) {
    for (const auto& issue : loaded.issues) {
        std::string where = issue.path.empty() ? std::string() : " (" + issue.path + ")";
        std::printf("%s: %s%s\n", issue.severity == fbr::Issue::Severity::Error ? "error" : "warning",
                    issue.message.c_str(), where.c_str());
    }
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    if (args.empty() || args[0] == "-h" || args[0] == "--help" || args[0] == "help") {
        printUsage();
        return args.empty() ? 1 : 0;
    }

    const std::string command = args[0];
    if (command != "validate" && command != "export" && command != "package") {
        std::fprintf(stderr, "Unknown command '%s'.\n\n", command.c_str());
        printUsage();
        return 2;
    }

    std::string projectPath;
    std::string target;
    std::string outDir;
    std::string runtimeDir;
    bool runBuild = true;
    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& arg = args[i];
        auto value = [&](const char* option) -> std::string {
            if (i + 1 >= args.size()) {
                std::fprintf(stderr, "Missing value for %s.\n", option);
                std::exit(2);
            }
            return args[++i];
        };
        if (arg == "--target") {
            target = value("--target");
        } else if (arg == "--out") {
            outDir = value("--out");
        } else if (arg == "--runtime") {
            runtimeDir = value("--runtime");
        } else if (arg == "--no-build") {
            runBuild = false;
        } else if (!arg.empty() && arg[0] == '-') {
            std::fprintf(stderr, "Unknown option '%s'.\n", arg.c_str());
            return 2;
        } else if (projectPath.empty()) {
            projectPath = arg;
        } else {
            std::fprintf(stderr, "Unexpected argument '%s'.\n", arg.c_str());
            return 2;
        }
    }
    if (projectPath.empty()) {
        std::fprintf(stderr, "Missing project file.\n\n");
        printUsage();
        return 2;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path fbrPath = fs::absolute(fs::path(projectPath), ec);
    fbr::projectio::LoadResult loaded = fbr::projectio::loadProject(fbrPath);
    printIssues(loaded);
    if (!loaded.ok) {
        std::fprintf(stderr, "Cannot load %s: %s\n", fbrPath.string().c_str(), loaded.error.c_str());
        return 1;
    }

    const fbr::Project& project = loaded.project;
    const std::string projectName = project.meta.name.empty() ? "Untitled" : project.meta.name;
    if (command == "validate") {
        std::printf("OK: %s (%zu scene(s), %zu symbol(s), %zu script(s), %zu visual script(s))\n",
                    projectName.c_str(), project.scenes.size(), project.symbols.size(), project.scripts.size(),
                    project.visualScripts.size());
        return 0;
    }

    fbr::exporting::ExportRequest request;
    request.fbrPath = fbrPath;
    request.assetSourceDir = loaded.assetRoot;
    if (command == "package") {
        request.targetId = "fbrpkg";
        request.outputDir = outDir.empty() ? fbrPath.parent_path() : fs::absolute(fs::path(outDir), ec);
    } else {
        request.targetId = target.empty() ? project.exportConfig.defaultTargetId : target;
        if (request.targetId.empty()) request.targetId = "linux-x86_64";
        request.outputDir = outDir.empty() ? (fbrPath.parent_path() / "dist") : fs::absolute(fs::path(outDir), ec);
        request.runBuild = runBuild;
        if (!runtimeDir.empty()) request.runtimeDir = fs::absolute(fs::path(runtimeDir), ec).string();
    }

    const fbr::exporting::ExportResult result = fbr::exporting::exportProject(project, request);
    for (const auto& line : result.log) std::printf("%s\n", line.c_str());
    std::printf("%s\n", result.message.c_str());
    if (!result.ok) {
        std::fprintf(stderr, "Export failed.\n");
        return 1;
    }
    if (!result.outputPath.empty()) std::printf("Output: %s\n", result.outputPath.string().c_str());
    return 0;
}
