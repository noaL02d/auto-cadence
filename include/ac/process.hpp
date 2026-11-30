#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace ac {

namespace fs = std::filesystem;

struct ProcessOptions {
    fs::path cwd;
    std::vector<std::pair<std::string, std::string>> env;
    int timeoutMs = 30000;
    std::string stdinText;
    std::function<void(std::uint64_t pid)> onStarted;
};

struct ProcessResult {
    bool started = false;
    bool timedOut = false;
    int exitCode = -1;
    std::string stdoutText;
    std::string stderrText;
    std::string error;
};

ProcessResult run_process(const std::vector<std::string>& argv, const ProcessOptions& options = {});

// Opens the system file manager at `path`. When `select` is true and `path` is
// a file, the file is highlighted. Returns an empty string on success, or a
// human-readable error.
std::string open_in_file_manager(const std::filesystem::path& path, bool select = false);

}  // namespace ac
