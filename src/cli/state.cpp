#include "ac/cli/state.hpp"

#include <algorithm>
#include <cctype>
#include <set>

#include "ac/util.hpp"

namespace ac::cli {
namespace {

std::string normalize_extension(std::string extension) {
    if (extension.empty()) return extension;
    if (extension.front() != '.') extension.insert(extension.begin(), '.');
    return util::lower(extension);
}

bool wildcard_match(std::string_view pattern, std::string_view text) {
    std::size_t pi = 0;
    std::size_t ti = 0;
    std::size_t star = std::string_view::npos;
    std::size_t mark = 0;
    while (ti < text.size()) {
        if (pi < pattern.size() && (pattern[pi] == '?' || pattern[pi] == text[ti])) {
            ++pi;
            ++ti;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star = pi++;
            mark = ti;
        } else if (star != std::string_view::npos) {
            pi = star + 1;
            ti = ++mark;
        } else {
            return false;
        }
    }
    while (pi < pattern.size() && pattern[pi] == '*') ++pi;
    return pi == pattern.size();
}

bool supported_extension(const std::filesystem::path& path,
                         const std::vector<std::string>& extensions) {
    const std::string ext = normalize_extension(util::path_to_utf8(path.extension()));
    return std::find(extensions.begin(), extensions.end(), ext) != extensions.end();
}

void add_file(std::vector<std::string>& out, const std::filesystem::path& path,
              const std::vector<std::string>& extensions, std::vector<std::string>& warnings,
              bool explicit_choice) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        warnings.push_back("skip missing: " + util::path_to_utf8(path));
        return;
    }
    std::filesystem::path full = path;
    if (full.is_relative()) full = std::filesystem::absolute(full, ec);
    full = std::filesystem::weakly_canonical(full, ec);
    const std::string text = util::path_to_utf8(full);
    if (!extensions.empty() && !supported_extension(full, extensions)) {
        if (!explicit_choice) return;
        const std::string ext = normalize_extension(util::path_to_utf8(full.extension()));
        warnings.push_back("no capability accepts " +
                           (ext.empty() ? std::string("this file type") : ext) + ": " + text);
    }
#ifdef _WIN32
    const std::string key = util::lower(text);
#else
    const std::string key = text;
#endif
    for (const auto& existing : out) {
#ifdef _WIN32
        if (util::lower(existing) == key) return;
#else
        if (existing == key) return;
#endif
    }
    out.push_back(text);
}

}  // namespace

std::filesystem::path state_path(const std::filesystem::path& home) {
    return home / ".ac-state.json";
}

Json CliState::to_json() const {
    Json out = Json::object();
    Json list = Json::array();
    for (const auto& file : files) list.push(Json(file));
    out["files"] = std::move(list);
    out["workflow"] = workflow;
    return out;
}

CliState CliState::load(const std::filesystem::path& home) {
    CliState state;
    std::error_code ec;
    const auto path = state_path(home);
    if (!std::filesystem::exists(path, ec)) return state;
    try {
        const Json data = load_json_file(path);
        for (const auto& item : data["files"].elements()) {
            if (item.is_string()) state.files.push_back(item.as_string());
        }
        state.workflow = data.get_string("workflow");
    } catch (const std::exception&) {
    }
    return state;
}

void CliState::save(const std::filesystem::path& home) const {
    util::ensure_dir(home);
    util::atomic_write(state_path(home), to_json().dump(2) + "\n");
}

std::vector<std::string> supported_input_extensions(const CapabilityRegistry& registry) {
    // Output-ish ports (out/report/log/...) also declare extensions; those are
    // results, not inputs, so they must not widen the input filter.
    static const std::set<std::string> output_ports = {
        "out", "output", "outputs", "dest", "destination", "target", "report", "log",
        "artifact", "artifacts", "result", "results"};
    std::set<std::string> extensions = {".brd", ".dsn", ".mcm", ".sip"};
    for (const Capability* capability : registry.all()) {
        for (const auto& port : capability->params) {
            if (port.type != "file" && port.type != "image") continue;
            if (output_ports.find(util::lower(port.name)) != output_ports.end()) continue;
            for (const auto& extension : port.extensions) {
                extensions.insert(normalize_extension(extension));
            }
        }
    }
    return std::vector<std::string>(extensions.begin(), extensions.end());
}

std::vector<std::string> expand_input_paths(const std::vector<std::string>& raw,
                                            const std::vector<std::string>& extensions,
                                            std::vector<std::string>& warnings,
                                            bool recursive) {
    std::vector<std::string> out;
    std::vector<std::string> normalized;
    for (const auto& extension : extensions) {
        normalized.push_back(normalize_extension(extension));
    }
    std::error_code ec;
    auto add_directory = [&](const std::filesystem::path& directory) {
        if (recursive) {
            std::filesystem::recursive_directory_iterator it(
                directory, std::filesystem::directory_options::skip_permission_denied, ec);
            const std::filesystem::recursive_directory_iterator end;
            for (; !ec && it != end; it.increment(ec)) {
                if (it->is_regular_file(ec)) {
                    add_file(out, it->path(), normalized, warnings, false);
                }
            }
            return;
        }
        for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
            if (entry.is_regular_file(ec)) {
                add_file(out, entry.path(), normalized, warnings, false);
            }
        }
    };
    for (const auto& item : raw) {
        if (item.find('*') != std::string::npos || item.find('?') != std::string::npos) {
            std::filesystem::path pattern = util::u8path(item);
            std::filesystem::path directory = pattern.parent_path();
            if (directory.empty()) directory = std::filesystem::current_path(ec);
            const std::string filename_pattern = util::path_to_utf8(pattern.filename());
            if (!std::filesystem::is_directory(directory, ec)) {
                warnings.push_back("skip missing: " + item);
                continue;
            }
            for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                if (!wildcard_match(filename_pattern, util::path_to_utf8(entry.path().filename()))) {
                    continue;
                }
                add_file(out, entry.path(), normalized, warnings, true);
            }
            continue;
        }
        const std::filesystem::path path = util::u8path(item);
        if (std::filesystem::is_directory(path, ec)) {
            add_directory(path);
            continue;
        }
        add_file(out, path, normalized, warnings, true);
    }
    return out;
}

}  // namespace ac::cli
