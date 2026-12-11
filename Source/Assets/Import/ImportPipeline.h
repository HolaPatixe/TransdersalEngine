#pragma once

#include "Core/Types.h"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace Transdersal::Assets::Import {

// A single import job describing one asset to import.
struct ImportJob {
    std::string id;                           // Stable job identifier
    std::filesystem::path sourcePath;         // Source file to import
    std::filesystem::path outputPath;         // Output cooked file
    std::string assetType;                    // "mesh", "texture", "material", etc.
    std::vector<std::string> dependsOn;       // Job IDs this job depends on
    int priority = 0;                         // Higher = more important
    std::function<bool(std::string*)> func;   // The actual import callable
};

// ImportPipeline executes import jobs, respecting dependencies.
// Independent jobs are executed in parallel using std::thread.
class ImportPipeline {
public:
    ImportPipeline();
    ~ImportPipeline();

    ImportPipeline(const ImportPipeline&) = delete;
    ImportPipeline& operator=(const ImportPipeline&) = delete;

    // Submits a job to the pipeline. Returns the job ID.
    std::string Submit(ImportJob job);

    // Executes all submitted jobs in dependency order, parallelizing
    // independent jobs across available threads.
    bool Run(std::string* error = nullptr);

    // Returns the number of jobs submitted.
    std::size_t JobCount() const noexcept { return jobs_.size(); }

    // Returns the number of jobs that completed successfully.
    std::size_t SucceededCount() const noexcept { return succeededCount_; }

    // Returns the number of jobs that failed.
    std::size_t FailedCount() const noexcept { return failedCount_; }

private:
    std::vector<ImportJob> jobs_;
    std::size_t succeededCount_ = 0;
    std::size_t failedCount_ = 0;
};

} // namespace Transdersal::Assets::Import
