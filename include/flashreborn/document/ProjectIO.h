#pragma once

#include "flashreborn/core/Json.h"
#include "flashreborn/document/Document.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fbr {

struct Issue {
    enum class Severity { Error, Warning };
    Severity severity = Severity::Error;
    std::string code;
    std::string message;
    std::string path;
};

struct ValidationResult {
    std::vector<Issue> issues;

    void add(Issue::Severity severity, const std::string& code, const std::string& message,
             const std::string& path = std::string());
    bool hasErrors() const;
    bool hasWarnings() const;
    bool ok() const { return !hasErrors(); }
    std::string summary() const;
};

struct ValidationOptions {
    std::filesystem::path assetRoot; // when set, asset files are checked on disk
    bool missingAssetFileIsError = false;
};

namespace projectio {

namespace fs = std::filesystem;

// JSON conversion (no file access).
Json toJson(const Project& project);
bool fromJson(const Json& json, Project& out, std::string* error = nullptr);
std::string serializeProject(const Project& project);
bool deserializeProject(const std::string& text, Project& out, std::vector<Issue>* issues = nullptr,
                        std::string* error = nullptr);

// Schema migration. Returns the migrated JSON and appends notes about applied migrations.
Json migrate(Json projectJson, int targetVersion = kCurrentSchemaVersion, std::vector<Issue>* notes = nullptr);

// Structural and reference validation of a document at the current schema version.
ValidationResult validate(const Json& projectJson, const ValidationOptions& options = {});

// File helpers.
fs::path assetRootFor(const fs::path& fbrPath);
fs::path autosavePathFor(const fs::path& fbrPath);
fs::path backupPathFor(const fs::path& fbrPath);

struct LoadResult {
    bool ok = false;
    Project project;
    std::vector<Issue> issues;
    std::string error;
    fs::path assetRoot;
    bool loadedFromBackup = false;
};

LoadResult loadProject(const fs::path& fbrPath);
bool saveProject(const Project& project, const fs::path& fbrPath, std::string* error = nullptr);

// Returns a path to a recoverable autosave when it is newer than the project file.
std::optional<fs::path> findRecoverableAutosave(const fs::path& fbrPath);

// .fbrpkg packaging: ZIP with manifest.json, project.fbr, and assets/.
struct PackageOptions {
    std::string sourceFbrPath; // informational; asset files are read from assetRootFor(sourceFbrPath)
};
bool packageProject(const Project& project, const fs::path& fbrPath, const fs::path& packagePath,
                    std::string* error = nullptr);
bool unpackPackage(const fs::path& packagePath, const fs::path& targetFbrPath, std::string* error = nullptr);

} // namespace projectio
} // namespace fbr
