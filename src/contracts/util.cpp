#include "ac/util.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

#include "ac/error.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

namespace ac::util {

namespace {

#ifdef _WIN32
std::wstring to_wide(std::string_view text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                         nullptr, 0);
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::string to_utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(),
                                         static_cast<int>(text.size()), nullptr, 0, nullptr,
                                         nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size,
                        nullptr, nullptr);
    return out;
}
#endif

std::string env_value(const std::string& name) {
    return get_env(name);
}

}  // namespace

fs::path u8path(std::string_view text) {
#if defined(__cpp_lib_char8_t)
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()),
                                  reinterpret_cast<const char8_t*>(text.data() + text.size())));
#else
    return fs::u8path(text.begin(), text.end());
#endif
}

std::string path_to_utf8(const fs::path& path) {
#if defined(__cpp_lib_char8_t)
    const std::u8string value = path.u8string();
    return std::string(reinterpret_cast<const char*>(value.data()), value.size());
#else
    return path.u8string();
#endif
}

fs::path executable_path() {
#ifdef _WIN32
    std::wstring buffer(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, buffer.data(),
                                          static_cast<DWORD>(buffer.size()));
    if (size == 0) return {};
    buffer.resize(size);
    return fs::path(buffer);
#elif defined(__linux__)
    std::vector<char> buffer(4096);
    const ssize_t size = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (size <= 0) return {};
    return fs::path(std::string(buffer.data(), static_cast<std::size_t>(size)));
#else
    return {};
#endif
}

std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw AcError("io", "IO001", "cannot open file: " + path_to_utf8(path));
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

void write_file(const fs::path& path, std::string_view data) {
    ensure_dir(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw AcError("io", "IO002", "cannot write file: " + path_to_utf8(path));
    }
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!output) {
        throw AcError("io", "IO003", "failed while writing file: " + path_to_utf8(path));
    }
}

void append_file(const fs::path& path, std::string_view data) {
    ensure_dir(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::app);
    if (!output) {
        throw AcError("io", "IO002", "cannot append file: " + path_to_utf8(path));
    }
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
}

void atomic_write(const fs::path& path, std::string_view data) {
    ensure_dir(path.parent_path());
    fs::path temp = path;
    temp += ".tmp";
    write_file(temp, data);
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec) {
        // Windows does not replace an existing file with rename.
        fs::remove(path, ec);
        ec.clear();
        fs::rename(temp, path, ec);
        if (ec) {
            fs::remove(temp, ec);
            throw AcError("io", "IO004", "cannot replace file: " + path_to_utf8(path));
        }
    }
}

void ensure_dir(const fs::path& path) {
    if (path.empty()) return;
    std::error_code ec;
    fs::create_directories(path, ec);
    if (ec && !fs::is_directory(path)) {
        throw AcError("io", "IO005", "cannot create directory: " + path_to_utf8(path));
    }
}

std::string now_iso8601() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &time);
#else
    gmtime_r(&time, &tm);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buffer;
}

std::string timestamp_compact() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d_%H%M%S", &tm);
    return buffer;
}

std::string random_hex(std::size_t bytes) {
    static thread_local std::mt19937_64 rng(std::random_device{}());
    std::uniform_int_distribution<int> dist(0, 255);
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes * 2);
    for (std::size_t i = 0; i < bytes; ++i) {
        const int value = dist(rng);
        out.push_back(digits[(value >> 4) & 0xF]);
        out.push_back(digits[value & 0xF]);
    }
    return out;
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string upper(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return value;
}

std::string trim(std::string value) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

bool starts_with(std::string_view value, std::string_view prefix) {
    return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

bool ends_with(std::string_view value, std::string_view suffix) {
    return value.size() >= suffix.size() &&
           value.substr(value.size() - suffix.size()) == suffix;
}

std::vector<std::string> split(std::string_view text, char delimiter) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find(delimiter, start);
        if (end == std::string_view::npos) {
            parts.emplace_back(text.substr(start));
            break;
        }
        parts.emplace_back(text.substr(start, end - start));
        start = end + 1;
    }
    return parts;
}

std::string replace_all(std::string value, std::string_view from, std::string_view to) {
    if (from.empty()) return value;
    std::size_t pos = 0;
    while ((pos = value.find(from, pos)) != std::string::npos) {
        value.replace(pos, from.size(), to);
        pos += to.size();
    }
    return value;
}

std::string get_env(const std::string& name) {
#ifdef _WIN32
    const std::wstring wide_name = to_wide(name);
    if (const wchar_t* value = _wgetenv(wide_name.c_str())) return to_utf8(value);
    // Windows environment names are case-insensitive; try the uppercase form too.
    const std::wstring upper_name = to_wide(upper(name));
    if (const wchar_t* value = _wgetenv(upper_name.c_str())) return to_utf8(value);
    return {};
#else
    if (const char* value = std::getenv(name.c_str())) return value;
    return {};
#endif
}

std::string expand_env(std::string text) {
    // ${NAME}
    std::size_t pos = 0;
    while ((pos = text.find("${", pos)) != std::string::npos) {
        const std::size_t end = text.find('}', pos + 2);
        if (end == std::string::npos) break;
        const std::string name = text.substr(pos + 2, end - pos - 2);
        const std::string value = env_value(name);
        if (value.empty()) {
            pos = end + 1;
            continue;
        }
        text.replace(pos, end - pos + 1, value);
        pos += value.size();
    }
    // %NAME%
    pos = 0;
    while ((pos = text.find('%', pos)) != std::string::npos) {
        const std::size_t end = text.find('%', pos + 1);
        if (end == std::string::npos) break;
        const std::string name = text.substr(pos + 1, end - pos - 1);
        if (name.empty()) {
            pos = end + 1;
            continue;
        }
        const std::string value = env_value(name);
        if (value.empty()) {
            pos = end + 1;
            continue;
        }
        text.replace(pos, end - pos + 1, value);
        pos += value.size();
    }
    return text;
}

bool is_absolute_u8(const std::string& text) {
    if (text.empty()) return false;
    const fs::path path = u8path(text);
    if (path.is_absolute()) return true;
#ifdef _WIN32
    // Handles "C:foo" and UNC edge cases that path::is_absolute rejects.
    if (text.size() >= 2 && std::isalpha(static_cast<unsigned char>(text[0])) && text[1] == ':') {
        return true;
    }
#endif
    return false;
}

}  // namespace ac::util
