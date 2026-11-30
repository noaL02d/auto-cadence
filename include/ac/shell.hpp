#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ac::cli {

// Starts the interactive shell. Requires a terminal; returns the exit code of
// the last command or 0.
int run_shell(const std::filesystem::path& home, const std::string& initial_workflow = "");

// Rewrites a command typed inside a workflow context so the normal CLI can
// execute it without repeating the workflow id. Exposed for unit tests.
std::vector<std::string> translate_shell_command(const std::string& workflow,
                                                 const std::vector<std::string>& argv);

// Splits a line typed into the interactive shell into argv tokens. Exposed for
// unit tests. On Windows backslashes are path separators, not escapes.
bool tokenize_shell_line(const std::string& line, std::vector<std::string>& out,
                         std::string& error);

}  // namespace ac::cli
