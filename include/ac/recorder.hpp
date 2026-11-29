#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "ac/driver.hpp"
#include "ac/model.hpp"

namespace ac {

namespace fs = std::filesystem;

class RunRecorder {
public:
    RunRecorder(fs::path runDir, std::string runId);

    void plan(const ExecutionPlan& plan);
    void event(const std::string& type, const std::string& level, const std::string& message,
               Json data = Json::object());
    void ui_attempt(const std::string& node, const std::string& capability,
                    const DriverAttempt& attempt);
    void session(const Json& snapshot);
    void complete(const RunSummary& summary);
    void artifact(const std::string& path);

    const fs::path& run_dir() const { return run_dir_; }
    const fs::path& artifacts_dir() const { return artifacts_dir_; }
    const std::vector<std::string>& artifacts() const { return artifacts_; }

private:
    fs::path run_dir_;
    fs::path artifacts_dir_;
    std::string run_id_;
    std::vector<std::string> artifacts_;
};

}  // namespace ac
