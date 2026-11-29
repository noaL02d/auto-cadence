#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ac::cli {

// Starts the interactive shell. Requires a terminal; returns the exit code of
// the last command or 0.
int run_shell(const std::filesystem::path& home);

// Rewrites a command typed inside a workflow context so the normal CLI can
// execute it without repeating the workflow id. Exposed for unit tests.
std::vector<std::string> translate_shell_command(const std::string& workflow,
                                                 const std::vector<std::string>& argv);

}  // namespace ac::cli
