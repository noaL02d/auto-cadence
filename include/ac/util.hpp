#pragma once

#include <chrono>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "ac/json.hpp"

namespace ac::util {

namespace fs = std::filesystem;

// Convert a UTF-8 string to a native filesystem path (safe for non-ASCII paths
// on Windows). All command-line and JSON paths are UTF-8.
fs::path u8path(std::string_view text);
std::string path_to_utf8(const fs::path& path);
fs::path executable_path();

std::string read_file(const fs::path& path);
void write_file(const fs::path& path, std::string_view data);
void append_file(const fs::path& path, std::string_view data);
void atomic_write(const fs::path& path, std::string_view data);
void ensure_dir(const fs::path& path);

std::string now_iso8601();
std::string timestamp_compact();
std::string random_hex(std::size_t bytes = 6);

std::string lower(std::string value);
std::string upper(std::string value);
std::string trim(std::string value);
bool starts_with(std::string_view value, std::string_view prefix);
bool ends_with(std::string_view value, std::string_view suffix);
std::vector<std::string> split(std::string_view text, char delimiter);
std::string replace_all(std::string value, std::string_view from, std::string_view to);

// Read an environment variable as UTF-8 (uses _wgetenv on Windows so Chinese
// install paths survive the ANSI codepage). Returns an empty string if unset.
std::string get_env(const std::string& name);

// Expand ${VAR} and %VAR% using the process environment. Unknown variables are
// left untouched so callers can report them.
std::string expand_env(std::string text);

bool is_absolute_u8(const std::string& text);

}  // namespace ac::util
