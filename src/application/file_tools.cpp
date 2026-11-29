#include "ac/file_tools.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

#include "ac/sha256.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

std::string normalize_extension(std::string extension) {
    if (extension.empty()) return extension;
    if (extension.front() != '.') extension.insert(extension.begin(), '.');
    return util::lower(extension);
}

}  // namespace

bool capability_accepts_extension(const Capability& capability, const std::string& extension) {
    const std::string ext = normalize_extension(extension);
    for (const auto& port : capability.params) {
        if (port.type != "file" && port.type != "image") continue;
        if (port.extensions.empty()) continue;
        for (const auto& allowed : port.extensions) {
            if (normalize_extension(allowed) == ext) return true;
        }
    }
    return false;
}

std::vector<FileCapabilityRef> capabilities_accepting(const CapabilityRegistry& registry,
                                                      const std::string& extension) {
    std::vector<FileCapabilityRef> out;
    const std::string ext = normalize_extension(extension);
    if (ext.empty()) return out;
    for (const Capability* capability : registry.all()) {
        for (const auto& port : capability->params) {
            if (port.type != "file" && port.type != "image") continue;
            if (port.extensions.empty()) continue;
            for (const auto& allowed : port.extensions) {
                if (normalize_extension(allowed) == ext) {
                    out.push_back({capability->id, port.name});
                    break;
                }
            }
        }
    }
    return out;
}

std::string file_modified_iso(const std::filesystem::file_time_type& time) {
    using namespace std::chrono;
    const auto system_time = time_point_cast<system_clock::duration>(
        time - std::filesystem::file_time_type::clock::now() + system_clock::now());
    const std::time_t seconds = system_clock::to_time_t(system_time);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%dT%H:%M:%S");
    return out.str();
}

std::string human_size(std::uintmax_t bytes) {
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    std::ostringstream out;
    if (unit == 0) {
        out << bytes << " B";
    } else {
        out << std::fixed << std::setprecision(1) << value << " " << units[unit];
    }
    return out.str();
}

Json file_info_json(const std::filesystem::path& path, bool with_hash,
                    const CapabilityRegistry& registry) {
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    std::filesystem::path absolute = path;
    if (absolute.is_relative()) absolute = std::filesystem::absolute(absolute, ec);
    if (exists) absolute = std::filesystem::weakly_canonical(absolute, ec);

    Json out = Json::object();
    out["path"] = util::path_to_utf8(absolute);
    out["exists"] = exists;
    out["kind"] = exists ? (std::filesystem::is_directory(absolute, ec) ? "directory" : "file")
                         : "missing";
    out["extension"] = util::path_to_utf8(absolute.extension());
    if (exists && std::filesystem::is_regular_file(absolute, ec)) {
        out["size"] = static_cast<long long>(std::filesystem::file_size(absolute, ec));
        out["modified"] = file_modified_iso(std::filesystem::last_write_time(absolute, ec));
        if (with_hash) {
            std::string error;
            const std::string digest = Sha256::hash_file(absolute, &error);
            if (error.empty()) out["sha256"] = digest;
        }
    }

    Json accepted = Json::array();
    if (exists) {
        for (const auto& ref : capabilities_accepting(registry, out["extension"].as_string())) {
            accepted.push(Json::Object{{"capability", ref.capability}, {"param", ref.param}});
        }
    }
    out["acceptedBy"] = std::move(accepted);
    return out;
}

}  // namespace ac
