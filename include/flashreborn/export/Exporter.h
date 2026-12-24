#pragma once

#include "flashreborn/document/Document.h"
#include "flashreborn/document/ProjectIO.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fbr::exporting {

namespace fs = std::filesystem;

struct ExportRequest {
    std::string targetId = "linux-x86_64"; // id from project.exportConfig.targets, or "fbrpkg"
    fs::path outputDir;                    // directory that receives the exported files
    fs::path fbrPath;                      // saved project file (for its asset folder); optional
    fs::path assetSourceDir;               // optional override for the project asset root
    bool runBuild = true;                  // run the Lime build after generating the Haxe project
    std::string runtimeDir;                // optional override for the bundled runtime/haxe template
};

struct ExportResult {
    bool ok = false;
    std::string message;
    std::vector<std::string> log;
    fs::path outputPath;
};

// An exporter turns a validated project into distributable output. Exporters are
// registered in ExporterRegistry and selected by export target.
class Exporter {
public:
    virtual ~Exporter() = default;
    virtual std::string id() const = 0;
    virtual std::string displayName() const = 0;
    virtual bool supports(const ExportTarget& target) const = 0;
    virtual ExportResult run(const Project& project, const ExportRequest& request) = 0;
};

class ExporterRegistry {
public:
    static ExporterRegistry& instance();

    void add(std::unique_ptr<Exporter> exporter);
    std::vector<Exporter*> all() const;
    Exporter* find(const std::string& id) const;
    Exporter* forTarget(const ExportTarget& target) const;

private:
    ExporterRegistry();
    std::vector<std::unique_ptr<Exporter>> exporters_;
};

// Locates the bundled Haxe runtime template (default: runtime/haxe in the repository
// or the path in $FBR_RUNTIME_DIR). Returns an empty path when it cannot be found.
fs::path findRuntimeTemplate(const std::string& overrideDir = std::string());

// Converts a name to a safe file-name stem.
std::string safeFileStem(const std::string& text);

// Validates the project, picks the exporter for request.targetId and runs it.
// A target id of "fbrpkg" packages the project as a .fbrpkg ZIP archive.
ExportResult exportProject(const Project& project, const ExportRequest& request);

} // namespace fbr::exporting
