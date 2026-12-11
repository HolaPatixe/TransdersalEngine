#include "ImportPipeline.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace Transdersal::Assets::Import {

ImportPipeline::ImportPipeline() = default;

ImportPipeline::~ImportPipeline() = default;

std::string ImportPipeline::Submit(ImportJob job) {
    if (job.id.empty()) {
        job.id = job.sourcePath.filename().string();
        std::replace(job.id.begin(), job.id.end(), '/', '_');
        std::replace(job.id.begin(), job.id.end(), '\\', '_');
        std::replace(job.id.begin(), job.id.end(), '.', '_');
    }
    jobs_.push_back(std::move(job));
    return jobs_.back().id;
}

bool ImportPipeline::Run(std::string* error) {
    if (error) error->clear();

    if (jobs_.empty()) {
        return true;
    }

    // Build index of job ID -> index
    std::unordered_map<std::string, std::size_t> idToIndex;
    for (std::size_t i = 0; i < jobs_.size(); ++i) {
        idToIndex[jobs_[i].id] = i;
    }

    std::vector<bool> completed(jobs_.size(), false);
    std::mutex completedMutex;
    std::atomic<std::size_t> completedCount{0};
    succeededCount_ = 0;
    failedCount_ = 0;

    auto runJob = [&](std::size_t idx) {
        auto& job = jobs_[idx];
        std::string err;
        bool ok = job.func ? job.func(&err) : false;
        {
            std::lock_guard<std::mutex> lock(completedMutex);
            if (ok) {
                ++succeededCount_;
            } else {
                ++failedCount_;
                if (error && !err.empty()) {
                    *error += "Job " + job.id + " failed: " + err + "\n";
                }
            }
            completed[idx] = true;
            ++completedCount;
        }
    };

    // Simple dependency-respecting execution: iterate until all complete
    std::vector<std::thread> threads;
    const auto hardwareThreads = std::thread::hardware_concurrency();
    const auto maxThreads = std::max<std::size_t>(1, hardwareThreads);

    bool progress = true;
    while (completedCount < jobs_.size() && progress) {
        progress = false;
        std::vector<std::size_t> readyIndices;

        {
            std::lock_guard<std::mutex> lock(completedMutex);
            for (std::size_t i = 0; i < jobs_.size(); ++i) {
                if (completed[i]) continue;
                bool depsOk = true;
                for (const auto& depId : jobs_[i].dependsOn) {
                    auto it = idToIndex.find(depId);
                    if (it == idToIndex.end() || !completed[it->second]) {
                        depsOk = false;
                        break;
                    }
                }
                if (depsOk) {
                    readyIndices.push_back(i);
                }
            }
        }

        // Launch ready jobs (bounded by maxThreads)
        std::size_t launched = 0;
        for (auto idx : readyIndices) {
            if (launched >= maxThreads) break;
            // Check if already launched/completed
            bool alreadyDone = false;
            {
                std::lock_guard<std::mutex> lock(completedMutex);
                alreadyDone = completed[idx];
            }
            if (!alreadyDone) {
                threads.emplace_back(runJob, idx);
                launched++;
                progress = true;
            }
        }

        // Join finished threads
        for (auto it = threads.begin(); it != threads.end();) {
            if (!it->joinable()) {
                it = threads.erase(it);
            } else {
                // Check if thread has finished (non-blocking check isn't
                // directly supported; we just join all at the end)
                ++it;
            }
        }

        if (!progress && completedCount < jobs_.size()) {
            // Deadlock - circular dependency or missing dependency
            if (error) *error = "Import pipeline: deadlock detected (circular or missing dependency).";
            break;
        }

        // Small sleep to avoid busy-waiting
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // Join all remaining threads
    for (auto& t : threads) {
        if (t.joinable()) t.join();
    }

    if (error && failedCount_ > 0) {
        *error += "Import pipeline: " + std::to_string(failedCount_) +
            " job(s) failed out of " + std::to_string(jobs_.size()) + ".\n";
    }

    return failedCount_ == 0;
}

} // namespace Transdersal::Assets::Import
